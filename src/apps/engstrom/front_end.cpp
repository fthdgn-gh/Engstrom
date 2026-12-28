#include "front_end.h"

#include "career_text.h"

#include "assets/frontend/game_text.h"
#include "assets/frontend/high_scores.h"

#include "assets/frontend/movie_info.h"
#include "core/game_files.h"
#include "core/log.h"
#include "core/sections.h"
#include "core/text.h"
#include "game/career/career_cheats.h"
#include "game/race/championship.h"
#include "game/race/elimination.h"
#include "platform/platform.h"
#include "play/showroom_view.h"
#include "video/decoder.h"

#include <algorithm>
#include <cstdlib>
#include <utility>

namespace engstrom {

namespace {

// The workshop's styling windows (CareerStylingShop).
bool stylingKind(const std::string& kind) {
    return kind == "careerstyling" || kind == "careerbodykit" || kind == "careersuppliers" || kind == "careerwheels" ||
           kind == "careerdecals" || kind == "careerneon" || kind == "careerdials" || kind == "careerice" ||
           kind == "careerhorns" || kind == "careertints" || kind == "careersponsor";
}

// The tuning list's drives (CareerPartsShop).
bool driveKind(const std::string& kind) {
    return kind == "careerexhaust" || kind == "careerride" || kind == "careerchip" || kind == "careergears";
}

// PAINT's windows (CareerPaintShop).
bool paintKind(const std::string& kind) {
    return kind == "careerpaint" || kind == "careerpaintchart" || kind == "careerpaintshine" ||
           kind == "careerrimcolour";
}

// The main menu's rows of the mods' arcade series: this and the list's number.
const std::string kModArcadeRow = "modarcade";

} // namespace

namespace {

// The length of the movie a window shows (its Movie element), from the
// movie's header; 0 when there is none.
float movieLength(const std::string& installDir, const assets::UiWindow& window) {
    for (const assets::UiElement& e : window.elements) {
        if (core::toLower(e.type) != "movie") continue;
        const assets::UiProperty* m = e.find("Movie");
        if (!m || m->values.empty()) continue;
        core::GameFiles files(installDir);
        if (auto data = files.readLoose("movies/" + m->values[0] + ".bik")) {
            if (auto info = assets::readMovieInfo(*data)) return float(info->seconds());
        }
    }
    return 0.0f;
}

} // namespace

FrontEnd::FrontEnd(gfx::Device& device, const play::ScreenSettings& settings, frontend::Flow flow,
                   std::vector<std::string> strings, const std::string& first, game::Options& options,
                   std::function<void()> saveOptions)
    : device_(device),
      options_(options),
      settings_(settings),
      flow_(std::move(flow)),
      strings_(std::move(strings)),
      audio_(settings.gameDir),
      movies_(device, settings.gameDir),
      arcade_(device, settings.gameDir, strings_, settings.widescreen),
      challenges_(device, settings.gameDir, strings_, settings.widescreen, assets::loadChallenges()),
      custom_(device, settings.gameDir, strings_, settings.widescreen, *arcade_.progress(), arcade_.races()),
      lan_(device, strings_, settings.gameDir, settings.widescreen, custom_),
      online_(strings_, jetText_, lan_),
      extras_(strings_, [this] { return recordsPath_ ? recordsPath_() : std::string(); }),
      career_(settings.gameDir, strings_),
      events_(device, settings.gameDir, strings_, settings.widescreen),
      careerSetUp_(device, settings.gameDir, strings_, settings.widescreen),
      gridWalk_(device, settings.gameDir, strings_, settings.widescreen),
      adviceScreen_(strings_),
      betScene_(device, settings.gameDir, strings_, settings.widescreen),
      careerAfter_(strings_),
      dealer_(device, settings.gameDir, strings_, settings.widescreen),
      carMenu_(device, settings.gameDir, strings_, settings.widescreen),
      dyno_(device, settings.gameDir, strings_, settings.widescreen),
      testDriveScene_(device, settings.gameDir, settings.widescreen),
      fade_(device),
      carSpec_(strings_),
      host_(device, settings.gameDir, strings_, settings.widescreen),
      phone_(strings_),
      info_(device, settings.gameDir, strings_, settings.widescreen),
      flyby_(device, settings.gameDir, settings.widescreen),
      shop_(strings_),
      parts_(strings_),
      styling_(strings_),
      paint_(strings_),
      scheme_(strings_),
      profileScreens_(strings_, settings.gameDir),
      optionsScreens_(options, strings_, [this] { optionsChanged(); }),
      saveOptions_(std::move(saveOptions)),
      sounds_([this](const std::string& name) { audio_.play(name); }) {
    for (assets::ChallengeList& list : assets::loadArcadeSeries()) {
        modArcades_.push_back(
            std::make_unique<ArcadeScreens>(device, settings.gameDir, strings_, settings.widescreen, std::move(list)));
    }
    if (!modArcades_.empty()) modArcade_ = modArcades_.front().get();
    audio_.setVolumes(options_.music, options_.sfx);
    audio_.setSpeechVolume(options_.speech);
    audio_.loadSpeech(settings.gameDir, assets::language().letter);
    movies_.setSoundOut([this](std::shared_ptr<audio::Stream> sound) { audio_.playMovieSound(std::move(sound)); });
    movies_.setAudioTrack(assets::language().movieTrack);
    readJetText();
    navigator_.onOpen = [this](const std::string& name) { opened(name); };
    navigator_.onClose = [this](const std::string& name) { closed(name); };
    first_ = first;
    navigator_.request(frontend::Navigator::Move::SwitchTo, first);
}

play::FrontEndWindow& FrontEnd::window(const std::string& name) {
    auto& w = windows_[core::toLower(name)];
    if (!w) {
        // `ui`: the game's window it is drawn from, when not its own.
        const frontend::Flow::Entry* e = flow_.window(name);
        static core::Section& opening = core::section("load: a window");
        const core::SectionTimer timer(opening);
        // The MODS screen's windows: the game's own files, never a mod's.
        const bool modsScreen = e && (core::toLower(e->get("kind")) == "mods" || core::toLower(name) == "mods_bg");
        w = std::make_unique<play::FrontEndWindow>(device_, settings_, name, e ? e->get("ui") : std::string(),
                                                   !modsScreen);
    }
    return *w;
}

void FrontEnd::opened(const std::string& name) {
    if (stale_.erase(core::toLower(name))) windows_.erase(core::toLower(name));
    play::FrontEndWindow& w = window(name);
    w.opened(navigator_);
    Screen s;
    if (const frontend::Flow::Entry* e = flow_.window(name)) {
        if (core::toLower(e->get("kind")) == "movie") {
            s.movieLength = movieLength(settings_.gameDir, w.screen().window());
            // The volume the window's code gives its movie (the Bink volume).
            audio_.setMovieVolume(e->number("movie_volume", 1.0f));
        }
        // Rows the window's code erases (`erase`: action words), each with a
        // bar of the list that follows it; once (a window is kept, and opens
        // again: a bar went with each opening, and the bars no longer matched).
        for (const std::string& action : e->list("erase", platform::target())) {
            if (w.eraseMenuItem(e->get("menu", "MENU"), action) && !e->get("follow").empty()) {
                w.eraseLastMenuItem(e->get("follow"));
            }
        }
        // A bar list that follows its text list (the main menu's BACKMENU).
        if (!e->get("follow").empty()) w.menus().follow(e->get("follow"), e->get("menu", "MENU"));
        // A movie the window's code names (`movie = "<element>:<name>"`), and the
        // elements its code hides.
        const std::string movie = e->get("movie");
        if (const size_t colon = movie.find(':'); colon != std::string::npos) {
            w.setMovie(movie.substr(0, colon), movie.substr(colon + 1));
        }
        for (const std::string& id : e->list("hide")) w.screen().setVisible(id, false);
        // A window shown over it (the loading screen's spinner).
        if (!e->get("overlay").empty()) navigator_.request(frontend::Navigator::Move::Overlay, e->get("overlay"));
        // The arcade lists fill themselves from the races and the progress.
        const std::string kind = core::toLower(e->get("kind"));
        useSeriesOf(*e);
        if (kind == "arcadeseries") {
            series_->openSeries(w);
            arcadeTutorialAsked_ = false;  // the question comes again on this visit
        }
        if (kind == "arcadekinds") series_->openKinds(w);
        if (kind == "arcaderaces") series_->openRaces(w);
        // A win since: the game's autosave, AUTOSAVING... on top of the list
        // (docs/formats/saves.md, "The port").
        if ((kind == "arcadeseries" || kind == "arcaderaces") && arcadeAutosave_) {
            arcadeAutosave_ = false;
            autosaveNotice_ = true;
            navigator_.request(frontend::Navigator::Move::Open, "autosave");
        }
        if (kind == "arcadeloading") series_->openLoading(w, afterRace_, loadingTips_);
        // Custom race's screens (shared in the LAN game: its screens after them).
        if (kind == "customgroups") {
            custom_.openGroups(w);
            lan_.openGroups(w);
        }
        // The LAN game's: the game list (the network started, else a
        // notice), the lobby, the car choice.
        if (kind == "linksearch" && !lan_.openSearch(w)) showMessage("lan_no_network");
        if (kind == "linklobby") {
            lan_.openLobby(w);
            careerSetUp_.lobbyOpened();
            careerSetUp_.setSources(career_.onlineCareer(), lan_.session());
            if (!careerSession()) custom_.resetType();
            if (careerSetUp_.staked()) settleStakeInLobby();
        }
        if (kind == "linkselcar") lan_.openCarChoice(w);
        // The online game's (a login first, as in the original).
        if (kind == "onlinelogon") {
            online_.openLogon(w);
            addServerRow(w);
        }
        if (kind == "onlineaccount") online_.openForm(w, core::toLower(name) == "online_create_gs");
        if (kind == "onlinemain") online_.openMain(w);
        // A pink slip left mid-race: its result (the original shows it on
        // ONLINE or the main menu, whichever comes).
        if (!stakeBox_.empty() && (kind == "onlinemain" || core::toLower(name) == "menu")) {
            showMessage(stakeBox_);
            stakeBox_.clear();
        }
        if (kind == "onlinearcadecreate") online_.openArcadeCreate(w);
        if (kind == "onlinecareercreate") online_.openCareerCreate(w);
        if (kind == "onlinecareersearch") online_.openCareerSearch(w);
        if (kind == "onlinearcadesearch") online_.openSearch(w);
        if (kind == "onlinearcaderesults") online_.openResults(w);
        if (kind == "onlinestats") online_.openScoreboard(w);
        if (kind == "onlinefriends") online_.openSocial(w, name);
        if (kind == "onlinebg" && !online_.backdropChild().empty())
            navigator_.request(frontend::Navigator::Move::Open, online_.backdropChild());
        // Split screen's menu: no player 2 yet; SPLITSCREEN with two devices.
        if (kind == "multimenu") {
            splitPad_ = -1;
            greySplit(w);
            // The game's code names the LAN row LAN MODE (english.txt 1661).
            if (frontend::Menu* menu = w.menus().find(e->get("menu", "MENU"))) {
                const int link = menu->find("link");
                if (link >= 0 && strings_.size() > 1661) {
                    std::vector<frontend::MenuItem> items = menu->items();
                    std::vector<std::string> captions;
                    // (The captions are lines of the window's caption file; the
                    // screen takes text. LAN MODE is english.txt's.)
                    for (size_t i = 0; i < items.size(); ++i) {
                        captions.push_back(int(i) == link ? strings_[1661]
                                                          : w.screen().caption(std::atoi(items[i].caption.c_str())));
                    }
                    w.screen().setMenuItems(e->get("menu", "MENU"), captions);
                    const int selected = menu->selected();
                    menu->setItems(items);
                    menu->select(selected);
                }
            }
        }
        if (kind == "splitcar") {
            custom_.openSplitCar(w);
            custom_.setSecondJoined(w, splitPad_ >= 0);
            splitPlayersInput();
        }
        if (kind == "customcar") custom_.openCar(w);
        if (kind == "customtype") {
            // FREE ROAM under SOLO, where a mod offers it (made once).
            const frontend::Menu* menu = w.menus().find("MENU");
            const int solo = menu ? menu->find("solo") : -1;
            if (solo >= 0 && menu->find("freeroam") < 0 && !careerSession() && game::readFreeRoamSettings().offered)
                addMenuRow(w, size_t(solo) + 1, "freeroam", assets::portText("freeroam.menu"));
            // ELIMINATION under RACE, likewise.
            const int race = menu ? menu->find("race") : -1;
            if (race >= 0 && menu->find("elimination") < 0 && !careerSession() &&
                game::readEliminationSettings().customRace)
                addMenuRow(w, size_t(race) + 1, "elimination", assets::portText("elimination.menu"));
            // CHAMPIONSHIP before it.
            if (race >= 0 && menu->find("championship") < 0 && !careerSession() &&
                game::readChampionshipSettings().customRace)
                addMenuRow(w, size_t(race) + 1, "championship", assets::portText("championship.menu"));
            custom_.openType(w);
        }
        if (kind == "customtype" && careerSession()) {
            openCareerType(w);
            stale_.insert(core::toLower(name));  // (its rows erased: made again for the next opening)
        }
        // The online career's set-up.
        if (kind == "onlinecareerdrivers" || kind == "onlinecareercars" || kind == "onlinecareergrid")
            careerSetUp_.setSources(career_.onlineCareer(), lan_.session());
        if (kind == "onlinecareerdrivers") careerSetUp_.openDrivers(w);
        if (kind == "onlinecareercars") careerSetUp_.openCars(w);
        if (kind == "onlinecareergrid") careerSetUp_.openGrid(w);
        if (kind == "customsetup") {
            custom_.openSetup(w);
            lan_.openSetup(w);
            if (custom_.askTutorial()) {
                tutorialReturn_ = name;
                showMessage("showoff_tutorial");
            }
        }
        if (kind == "tutorial") openTutorial(w);
        // The career's opening: the map about the window's `pivot`, the menu
        // music down to a fifth under the narration.
        if (kind == "careerflyby") {
            const std::vector<std::string> p = e->list("pivot");
            core::Vec3 pivot;
            if (p.size() == 3)
                pivot = {std::strtof(p[0].c_str(), nullptr), std::strtof(p[1].c_str(), nullptr),
                         std::strtof(p[2].c_str(), nullptr)};
            flyby_.open(w, pivot);
            audio_.setMusicShare(e->number("music", 1.0f));
        }
        // The hub: its header; a notice the day's rules bring (the bail-out,
        // the free repair) over it.
        if (kind == "careerhub") careerFromRace_ = false;
        if (kind == "careerhub" && career_.openHub(w) > 0) showMessage("career_notice");
        // The calendar: its own events, the view on today's week the first
        // time; a career just completed says so.
        if (kind == "careercalendar" && career_.calendar() && career_.calendar()->open(w, !calendarOpened_)) {
            showMessage("career_complete");
            // ... and the Extreme Nitrous arcade series opens.
            arcade_.progress()->openExtreme();
            saveArcadeProgress();
        }
        if (kind == "careercalendar") calendarOpened_ = true;
        if (kind == "careerkey") openCalendarKey(w);
        // An advice just chosen: the calendar shows its event.
        if (kind == "careercalendar" && career_.career() && career_.calendar() && career_.career()->advice.shown) {
            career_.career()->advice.shown = false;
            career_.calendar()->focusEvent(w, career_.career()->advice.event);
        }
        if (kind == "careeradvice" && career_.career()) adviceScreen_.open(w, *career_.career());
        if (kind == "careercalendar" && career_.career()) career_.career()->pinkSlipLost = false;
        if (kind == "careermeeting") events_.openMeeting(w);
        if (kind == "careercars") {
            events_.openCars(w);
            if (events_.askTutorial()) {
                tutorialReturn_ = name;
                showMessage("showoff_tutorial");
            }
        }
        if (kind == "careerdrivers") events_.openDrivers(w);
        if (kind == "careerslip") gridWalk_.openSlip(w);
        if (kind == "careerresults") events_.openResults(w);
        if (kind == "careergridwalk" && career_.career() && events_.meeting())
            gridWalk_.open(w, *career_.career(), *events_.meeting(), events_.nextRaceText());
        if (kind == "careersummary" && career_.career()) careerAfter_.openSummary(w, *career_.career());
        if (kind == "careerdealer" && career_.career())
            dealer_.openList(w, *career_.career(), CareerDealer::Mode::Dealer);
        if (kind == "careerworkshop" && career_.career())
            dealer_.openList(w, *career_.career(), CareerDealer::Mode::Workshop);
        if (kind == "careercarbuy") dealer_.openBuy(w);
        if (kind == "careercarmenu" && career_.career()) {
            carMenu_.open(w, *career_.career(), carselCar_, careerFromRace_);
            // A car that needs no repair: the soundtrack instead of the menu
            // music.
            if (!carMenu_.needsRepair()) switchToSoundtrack();
        }
        // The crew and stats screens.
        if (kind == "careercrew" || kind == "careerrespectoverview" || kind == "careerrespecthelp" ||
            kind == "careerstatsmenu" || kind == "careerstats" || kind == "careerstatscars" ||
            kind == "careercitymap") {
            info_.use(career_.career());
            if (kind == "careercitymap") {
                info_.openMap(w);
                audio_.setMusicShare(0.25f);
            }
            if (kind == "careercrew") info_.openCrew(w);
            if (kind == "careerrespectoverview") info_.openOverview(w);
            if (kind == "careerrespecthelp") info_.openHelp(w);
            if (kind == "careerstatsmenu") info_.openStatsMenu(w);
            if (kind == "careerstats") info_.openGraph(w);
            if (kind == "careerstatscars") info_.openCars(w);
        }
        // CAR SPEC: another car's view brings the logos overlay with it.
        if (kind == "careercarspec" && carSpec_.open(w))
            navigator_.request(frontend::Navigator::Move::Overlay, "car_statslogos");
        if (kind == "careercarspeclogos") carSpec_.openLogos(w);
        if (kind == "careerhostsetup") {
            if (career_.career()) game::career::advice::hostSetupOpened(*career_.career());
            host_.setMiles(!options_.kph);
            host_.openSetup(w);
        }
        if (kind == "careerhostrace") host_.openRace(w);
        // CUSTOMIZE: the car's styling shops start from it, the orbit
        // turning again.
        if (name == "custmenu" && career_.career() && carMenu_.car() >= 0) {
            preview_.use(*career_.career(), carMenu_.car(), carMenu_.view());
            parts_.setPreview(&preview_);
            styling_.use(*career_.career(), carMenu_.car(), carMenu_.view(), &preview_, !options_.kph);
            // PAINT's visit starts here (nothing CUSTOMIZE does changes the
            // paint, so its colours are the ones at PAINT).
            paint_.use(*career_.career(), carMenu_.car(), &preview_);
            paint_.beginVisit();
            styling_.setHorn([this](const std::string& sound) { audio_.playStoppable(sound); });
            if (carMenu_.view()) carMenu_.view()->resumeOrbit();
        }
        if (paintKind(kind)) {
            using PC = CareerPaintShop::Choice;
            if (paint_.open(kind, w, window("carsel")) == PC::Box) {
                careerBoxLine_ = paint_.boxLine();
                showMessage("career_part_box");
            }
        }
        if (stylingKind(kind)) {
            using SC = CareerStylingShop::Choice;
            const SC c = styling_.open(kind, w, window("carsel"));
            if (c == SC::Ask) showMessage("career_style_buy");
            if (c == SC::Box) {
                careerBoxLine_ = styling_.boxLine();
                showMessage("career_part_box");
            }
        }
        // CUSTOMIZE's part-by-part buying.
        if (kind == "careerpartcategories" || kind == "careerpartlevels") parts_.closeMakers(window("carsel"));
        if (kind == "careerpartcategories") {
            if (const int box = parts_.openCategories(w, window("carsel")); box > 0) {
                careerBoxLine_ = box;
                showMessage("career_part_box");
            }
        }
        if (kind == "careerpartlevels") parts_.openLevels(w);
        if (kind == "careerscheme") scheme_.open(w);
        // The dynamometer: the menu music off, the soundtrack at a quarter.
        if (kind == "careerdyno" && career_.career()) {
            dyno_.open(w, *career_.career(), carselCar_, !options_.kph, options_.sfx);
            audio_.fadeMusicShare(0.0f);
            soundtrackTarget_ = 0.25f;
        }
        // The test drive's cut scene (Open: the game lowers the menu music,
        // which is not playing in the workshop; the soundtrack goes on).
        if (kind == "careertestdrivescene" && career_.career())
            testDriveScene_.open(w, *career_.career(), testDriveCar_, options_.sfx);
        if (driveKind(kind)) {
            parts_.setPreview(&preview_);
            parts_.openDrive(kind, w, window("carsel"));
            // The exhausts' and the gears' meters.
            if (kind == "careerexhaust" || kind == "careergears")
                navigator_.request(frontend::Navigator::Move::Overlay, "performance");
        }
        if (kind == "careerpartmakers") {
            parts_.openMakers(w);
            navigator_.request(frontend::Navigator::Move::Overlay, "performance");
        }
        if (kind == "careertuningshop" && career_.career() && carMenu_.car() >= 0)
            shop_.open(w, *career_.career(), carMenu_.car());
        if (kind == "careerhostsummary") host_.openSummary(w);
        if (kind == "careerrespect" && career_.career()) {
            careerAfter_.setSpeaker([this](int entry) {
                if (entry < 0)
                    audio_.stopSpeech();
                else
                    audio_.playSpeech(entry);
            });
            careerAfter_.openRespect(w, *career_.career());
            audio_.setMusicShare(0.25f);
        }
        if (kind == "careerrespectmsg" && career_.career()) careerAfter_.openPopup(w, *career_.career());
        if (kind == "careerbetafter" && career_.career() && events_.meeting()) {
            betScene_.openAftermath(w, *career_.career(), *events_.meeting());
            audio_.setMusicShare(0.0f);
            audio_.setMovieVolume(options_.speech);
        }
        if (kind == "careerbet" && career_.career() && events_.meeting()) {
            // The leader speaks at the SPEECH volume; the music is silenced.
            betScene_.open(w, *career_.career(), *events_.meeting());
            audio_.setMusicShare(0.0f);
            audio_.setMovieVolume(options_.speech);
        }
        if (kind == "profiles") openProfiles(w);
        // EXTRAS' SAVE: "SAVING..." (english.txt 1611) while the profile is
        // written; the arcade's notice: the window's own AUTOSAVING....
        if (kind == "saving") {
            constexpr size_t kSaving = 1611;
            if (autosaveNotice_)
                w.screen().setText("TEXT", w.screen().caption(0));
            else if (kSaving < strings_.size())
                w.screen().setText("TEXT", strings_[kSaving]);
            w.screen().setVisible("PROGRESS_BAR", false);
            savePending_ = !autosaveNotice_;
        }
        if (kind == "keyboard") profileScreens_.openKeyboard(w);
        if (kind == "chooselogo") profileScreens_.openLogo(w);
        if (kind == "choosephone" && !careerPhoneOpen()) profileScreens_.openPhone(w);
        // The phone: the music low while it is open; the player's opening
        // brings the contacts over it.
        if (kind == "careerphone") {
            phone_.use(career_.career());
            phone_.setMiles(!options_.kph);
            phone_.setSpeaker([this](int entry) {
                if (entry < 0)
                    audio_.stopSpeech();
                else
                    audio_.playSpeech(entry);
            });
            audio_.setMusicShare(0.25f);
            if (phone_.openPhone(w)) navigator_.request(frontend::Navigator::Move::Open, "cmsmobilephonecontacts");
        }
        if (kind == "careerphonecontacts") phone_.openContacts(w);
        if (kind == "careerphonemenu" && phone_.openAnswers(w)) showMessage("career_phone_host_rights");
        if (kind == "saveprofile") {
            // A driver of the name already: the game asks to overwrite.
            if (profileActions_.exists && profileActions_.exists(profileScreens_.name())) {
                showMessage("profile_exists");
            } else {
                saveNewProfile();
            }
        }
        if (kind == "hiscores") extras_.openHiScores(w);
        if (kind == "credits") extras_.openCredits(w);
        if (kind == "cheats") extras_.openCheats(w);
        if (kind == "customloading") custom_.openLoading(w, loadingTips_);
        if (kind == "careerloading") openCareerLoading(w);
        if (kind == "arcaderesults") series_->openResults(w);
        // OPTIONS: its menu, and each page. The backdrop opens its window on
        // top (`open`).
        if (kind == "optionsmenu") optionsScreens_.openMenu(w);
        if (kind == "menu" && core::toLower(name) == "menu") {
            addModsRow(w);
            // CHALLENGE SERIES and the mods' arcade series under the arcade's row (made once too).
            const frontend::Menu* menu = w.menus().find("MENU");
            const int arcade = menu ? menu->find("instant") : -1;
            if (arcade >= 0 && menu->find("challenges") < 0 && challenges_.progress()->seriesCount() > 0)
                addMenuRow(w, size_t(arcade) + 1, "challenges", challenges_.menuName());
            for (size_t i = modArcades_.size(); arcade >= 0 && i-- > 0;) {
                const std::string action = kModArcadeRow + std::to_string(i);
                if (menu->find(action) < 0) addMenuRow(w, size_t(arcade) + 1, action, modArcades_[i]->menuName());
            }
        }
        if (kind == "mods" && mods_) mods_->open(w);
        if (kind == "optionssongs") {
            if (songs_) songs_->open(w);
        } else if (kind == "optionscontrols") {
            if (controls_) controls_->open(w);
        } else if (kind.rfind("options", 0) == 0 && kind != "optionsmenu") {
            if (kind == "optionsdisplay") displayBefore_ = options_;
            optionsScreens_.openPage(kind, w);
        }
        if (!e->get("open").empty()) navigator_.request(frontend::Navigator::Move::Open, e->get("open"));
        // The texts the window's code makes Multiline.
        for (const std::string& id : e->list("multiline")) w.screen().setMultiline(id, true);
        applyCaptions(name);
    }
    screens_[core::toLower(name)] = s;
    std::string memory;
    if (core::diagnosticsOn()) {
        memory = platform::memoryNote();
        memory += (memory.empty() ? "gpu " : ", gpu ") + gfx::describe(device_.holding());
    }
    core::logInfo("front end: " + name + " (" + std::to_string(clock_) + " s)" + (memory.empty() ? "" : ", " + memory));
}

void FrontEnd::applyCaptions(const std::string& name) {
    // `captions`: texts the window's code fills from the game's text,
    // "<element>:<english.txt line>[|<the line with a pad in use>[|<Engstrom's
    // text with the screen in use>]]" (in the language in use): PRESS ENTER,
    // PRESS START with a pad, TAP THE SCREEN on a phone (config/strings.toml).
    const frontend::Flow::Entry* e = flow_.window(name);
    if (!e) return;
    for (const std::string& c : e->list("captions")) {
        const size_t colon = c.find(':');
        if (colon == std::string::npos) continue;
        const size_t bar = c.find('|', colon);
        const size_t touchBar = bar == std::string::npos ? bar : c.find('|', bar + 1);
        if (promptTouch_ && touchBar != std::string::npos) {
            window(name).screen().setText(c.substr(0, colon), assets::portText(c.substr(touchBar + 1)));
            continue;
        }
        int line = std::atoi(c.c_str() + colon + 1);
        if (promptPad_ && bar != std::string::npos) line = std::atoi(c.c_str() + bar + 1);
        if (line >= 0 && size_t(line) < strings_.size()) {
            window(name).screen().setText(c.substr(0, colon), strings_[size_t(line)]);
        }
    }
}

void FrontEnd::setPromptPad(bool pad) {
    if (pad == promptPad_) return;
    promptPad_ = pad;
    for (const auto& [name, screen] : screens_) applyCaptions(name);
}

void FrontEnd::setPromptTouch(bool touch) {
    if (touch == promptTouch_) return;
    promptTouch_ = touch;
    for (const auto& [name, screen] : screens_) applyCaptions(name);
}

void FrontEnd::closed(const std::string& name) {
    window(name).closing(navigator_);
    screens_.erase(core::toLower(name));
    // The workshop left: the soundtrack fades out, the menu music is back;
    // the dynamometer left: the soundtrack at MUSIC again.
    if (const frontend::Flow::Entry* e = flow_.window(name)) {
        const std::string kind = core::toLower(e->get("kind"));
        if (kind == "careercarmenu") restoreMenuMusic();
        if (kind == "careerdyno") soundtrackTarget_ = 1.0f;
        if (kind == "careertestdrivescene") testDriveScene_.close();
    }
    if (const frontend::Flow::Entry* e = flow_.window(name); e && core::toLower(e->get("kind")) == "optionssongs") {
        if (songs_) songs_->close();
    }
    // The tutorial videos stop with their window (the windows they go back
    // to have no movie of their own to take over).
    if (const frontend::Flow::Entry* e = flow_.window(name); e && core::toLower(e->get("kind")) == "tutorial") {
        movies_.stop();
    }
    if (const frontend::Flow::Entry* e = flow_.window(name)) {
        if (core::toLower(e->get("music")) == "after") audio_.startMusic();
    }
    // The phone closed: the music back; a booked event takes the player to
    // it (the days pass), a refusal's respect change shows.
    if (const frontend::Flow::Entry* e = flow_.window(name); e && core::toLower(e->get("kind")) == "careerphone") {
        audio_.setMusicShare(1.0f);
        audio_.stopSpeech();
        game::career::CareerPhone::RespectChange change;
        if (const int slot = phone_.takeBooked(); slot >= 0 && career_.career()) {
            career_.career()->travelTo(slot);
            meetingEvent_ = slot;
            events_.begin(*career_.career(), slot);
            navigator_.request(frontend::Navigator::Move::SwitchTo, "cmsatmeeting");
        } else if (phone_.takeRespectChange(change)) {
            careerAfter_.setPopup(change.crew, int(change.newRespect - change.change), int(change.change), "");
            navigator_.request(frontend::Navigator::Move::Open, "cmsrespectmsg");
        }
        // The screen beneath shows the money and date as they are now (a
        // phone bought, a mate joined).
        const std::string below = navigator_.top();
        if (!below.empty() && career_.career()) career_.showHeader(window(below));
    }
}

std::string FrontEnd::text(const frontend::Flow::Entry& message) const {
    // `lines`: english.txt lines, one under another; or a `text` of the
    // port's own.
    std::string out = message.get("text");
    for (const std::string& n : message.list("lines", platform::target())) {
        const int line = std::atoi(n.c_str());
        if (line < 0 || size_t(line) >= strings_.size()) continue;
        if (!out.empty()) out += "\n";
        out += strings_[size_t(line)];
    }
    // `career_text`: what the career's box adds to its first line (a fee, a
    // repair's cost), then `then_lines`.
    if (const std::string what = message.get("career_text"); !what.empty()) {
        if (what == "fee") out += events_.feeText();
        if (what == "repair") out += " " + careerMoney(events_.repairCost());
        if (what == "online_repair") out += " " + careerMoney(careerSetUp_.repairCost());
        if (what == "bet_ask") {
            for (int l : betScene_.askLines()) {
                if (l < 0 || size_t(l) >= strings_.size()) continue;
                if (!out.empty()) out += "\n";
                out += strings_[size_t(l)];
            }
        }
        if (what == "bet_note") out += betScene_.note();
        if (what == "intro_bill") out += careerMoney(repairBill_);
        if (what == "buy") {
            out += " " + dealer_.price();
            if (strings_.size() > 86) out += "\n" + strings_[86];
        }
        if (what == "carmenu_repair" || what == "carmenu_sell") {
            out += " " + (what == "carmenu_repair" ? carMenu_.repairPrice() : carMenu_.sellPrice());
            if (strings_.size() > 86) out += "\n" + strings_[86];
        }
        if (what == "phone_price") out += phone_.price();
        if (what == "part_buy") out += parts_.buyText();
        if (what == "gears_ask") out += parts_.gearsText();
        if (what == "gearbox_buy") out += parts_.gearboxText();
        if (what == "scheme") out += scheme_.text();
        if (what == "style_buy") out += styling_.buyText();
        if (what == "paint_ask") out += paint_.askText();
        if (what == "part_remove") out += parts_.removeText();
        if (what == "part_box" && careerBoxLine_ > 0 && size_t(careerBoxLine_) < strings_.size())
            out += strings_[size_t(careerBoxLine_)];
        if (what == "shop_none") out += shop_.noPacksText();
        if (what == "shop_buy") out += shop_.buyText();
        if (what == "host_refusal") out += host_.refusal();
        // The LAN game's CHANGE CAR: "Back out" "?" then ARE YOU SURE? under it.
        if (what == "back_out") {
            out += "?";
            if (strings_.size() > 86) out += "\n" + strings_[86];
        }
        if (what == "host_cost") {
            out += host_.cost();
            if (strings_.size() > 86) out += "\n" + strings_[86];
        }
        if (what == "workshop_repair") {
            out += " " + dealer_.repairText();
            if (strings_.size() > 86) out += "\n" + strings_[86];
        }
        if (what == "stake_note") out += stakeNote_;
        if (what == "grid_leave") {
            const int l = gridWalk_.leaveLine();
            if (l > 0 && size_t(l) < strings_.size()) out += strings_[size_t(l)];
        }
        for (const std::string& n : message.list("then_lines")) {
            const int l = std::atoi(n.c_str());
            if (l >= 0 && size_t(l) < strings_.size()) out += "\n" + strings_[size_t(l)];
        }
    }
    // `career_line`: the line the career's screens chose (its notices).
    if (message.get("career_line") == "yes" && career_.noticeLine() > 0 &&
        size_t(career_.noticeLine()) < strings_.size()) {
        if (!out.empty()) out += "\n";
        out += strings_[size_t(career_.noticeLine())];
    }
    // `cheat_line`: the line of the cheat just entered, or its own text.
    if (message.get("cheat_line") == "yes") {
        if (extras_.cheatMessage() > 0 && size_t(extras_.cheatMessage()) < strings_.size()) {
            out += strings_[size_t(extras_.cheatMessage())];
        } else {
            out += extras_.cheatText(assets::language().id);
        }
    }
    // `jet_lines`: jettext<letter>.txt lines (the save messages; its PC block).
    for (const std::string& n : message.list("jet_lines")) {
        const int line = std::atoi(n.c_str());
        if (line < 0 || size_t(line) >= jetText_.size()) continue;
        if (!out.empty()) out += "\n";
        out += jetText_[size_t(line)];
    }
    // `port_line`: Engstrom's own text of that name (config/strings.toml).
    if (const std::string key = message.get("port_line"); !key.empty()) {
        if (!out.empty()) out += "\n";
        out += assets::portText(key);
    }
    // `online_line`: the line the online screens chose (a login's error).
    if (message.get("online_line") == "yes" && online_.messageLine() > 0 &&
        size_t(online_.messageLine()) < strings_.size()) {
        if (!out.empty()) out += "\n";
        out += strings_[size_t(online_.messageLine())];
    }
    // `online_question`: the online screens' YES / NO question.
    if (message.get("online_question") == "yes") {
        if (!out.empty()) out += "\n";
        out += online_.question();
    }
    // `mods_detail`: why the mods were not loaded.
    if (message.get("mods_detail") == "yes" && !modsNotice_.empty()) out += "\n" + modsNotice_;
    // `after`: text of the port's own after the lines (the port number).
    out += message.get("after");
    // `profile_name`: the profile DELETE asks about, and "?", after the line.
    if (message.get("profile_name") == "yes") {
        if (!out.empty() && out.back() != ' ') out += ' ';
        out += deleteName_ + "?";
    }
    return out;
}

void FrontEnd::useSeriesOf(const frontend::Flow::Entry& e) {
    if (core::toLower(e.get("kind")).rfind("arcade", 0) != 0) return;
    const std::string set = e.get("set");
    series_ = set == "challenges" ? &challenges_ : set == "modarcade" && modArcade_ ? modArcade_ : &arcade_;
}

void FrontEnd::addModsRow(play::FrontEndWindow& w) {
    const frontend::Menu* menu = w.menus().find("MENU");
    if (!mods_ || !menu || menu->find("mods") >= 0) return;  // made once; the window is kept
    const int quit = menu->find("quit");
    addMenuRow(w, quit >= 0 ? size_t(quit) : menu->items().size(), "mods", assets::portText("mods.menu"));
}

void FrontEnd::addMenuRow(play::FrontEndWindow& w, size_t at, const std::string& action, const std::string& caption) {
    frontend::Menu* menu = w.menus().find("MENU");
    if (!menu) return;
    std::vector<frontend::MenuItem> items = menu->items();
    std::vector<std::string> captions = w.screen().shownCaptions("MENU");  // with the rows added before
    frontend::MenuItem row;
    row.action = action;
    items.insert(items.begin() + std::ptrdiff_t(at), row);
    captions.resize(std::max(captions.size(), at));
    captions.insert(captions.begin() + std::ptrdiff_t(at), caption);
    w.screen().setMenuItems("MENU", captions);
    menu->setItems(items);
    // A bar behind it, as the rows' (BACKMENU follows MENU).
    if (frontend::Menu* bars = w.menus().find("BACKMENU"); bars && !bars->items().empty()) {
        std::vector<frontend::MenuItem> barItems = bars->items();
        const size_t from = std::min(at, barItems.size() - 1);
        w.screen().duplicateMenuItem("BACKMENU", from);
        barItems.insert(barItems.begin() + std::ptrdiff_t(from), barItems[from]);
        bars->setItems(barItems);
    }
}

void FrontEnd::showMessage(const std::string& name) {
    const frontend::Flow::Entry* m = flow_.message(name);
    if (!m) {
        core::logWarning("front end: no message " + name);
        return;
    }
    const std::string choices = core::toLower(m->get("choices", "ok"));
    const bool yesNo = choices == "yesno", none = choices == "none";
    messageBox_ = std::make_unique<play::MsgBox>(device_, settings_, text(*m),
                                                 yesNo  ? play::MsgBox::Choices::YesNo
                                                 : none ? play::MsgBox::Choices::None
                                                        : play::MsgBox::Choices::Ok,
                                                 navigator_);
    if (yesNo && m->get("start") == "yes") messageBox_->startOnYes();
    messageName_ = name;
    navigator_.showMessage({text(*m),
                            yesNo  ? frontend::Navigator::Message::Choices::YesNo
                            : none ? frontend::Navigator::Message::Choices::None
                                   : frontend::Navigator::Message::Choices::Ok,
                            true, name});
}

void FrontEnd::closeMessage() {
    if (!navigator_.message()) return;
    navigator_.closeMessage();
    messageBox_.reset();
    messageName_.clear();
}

void FrontEnd::applyDisplay(const game::Options& o) {
    settings_.widescreen = o.widescreen;
    arcade_.setWidescreen(o.widescreen);
    challenges_.setWidescreen(o.widescreen);
    for (const auto& list : modArcades_) list->setWidescreen(o.widescreen);
    custom_.setWidescreen(o.widescreen);
    lan_.setWidescreen(o.widescreen);
    careerSetUp_.setWidescreen(o.widescreen);
    flyby_.setWidescreen(o.widescreen);
    if (applyDisplay_) applyDisplay_(o);
}

void FrontEnd::stepMessage(frontend::UiCode code, float seconds) {
    play::MsgBox::Answer answer = messageBox_->step(code, seconds, sounds_);
    // Keep the display? No answer in `timeout` seconds is a NO.
    if (messageName_ == "display_keep" && answer == play::MsgBox::Answer::None) {
        displayAsked_ += seconds;
        const frontend::Flow::Entry* m = flow_.message(messageName_);
        if (displayAsked_ >= (m ? m->number("timeout", 15.0f) : 15.0f)) answer = play::MsgBox::Answer::No;
    }
    if (answer == play::MsgBox::Answer::None) return;
    const std::string name = messageName_;
    navigator_.closeMessage();
    messageBox_.reset();
    messageName_.clear();
    const char* word = answer == play::MsgBox::Answer::Yes ? "yes" : answer == play::MsgBox::Answer::No ? "no" : "ok";
    // VIEW SHOWOFF TUTORIAL?: the videos, or on (the arcade's race loads;
    // the custom race's setup and the career's car choice stay).
    if (name == "showoff_tutorial") {
        if (answer == play::MsgBox::Answer::Yes) {
            navigator_.request(frontend::Navigator::Move::SwitchTo, "vid_tutorial");
        } else if (tutorialReturn_ != navigator_.top() && !tutorialReturn_.empty()) {
            navigator_.request(frontend::Navigator::Move::SwitchTo, tutorialReturn_);
        }
        return;
    }
    // The LAN game's: leave (the host past the lobby: everyone to the
    // lobby); CHANGE CAR's BACK OUT? (the car before); no network.
    if (name == "lan_leave_lobby" || name == "lan_leave_host" || name == "lan_leave_client") {
        if (answer == play::MsgBox::Answer::Yes) followLan(navigator_.top(), lan_.leave());
        return;
    }
    // The online game's: replace the stored account? sign out?
    if (name == "online_replace_account") {
        followOnline(navigator_.top(), online_.replaceAnswered(answer == play::MsgBox::Answer::Yes));
        return;
    }
    if (name == "online_sign_out") {
        if (answer == play::MsgBox::Answer::Yes) {
            online_.signOut();
            navigator_.request(frontend::Navigator::Move::SwitchTo, "menu");
        }
        return;
    }
    if (name == "online_none_found") {
        followOnline(navigator_.top(), online_.noneFoundAnswered(answer == play::MsgBox::Answer::Yes));
        return;
    }
    if (name == "online_ask") {
        followOnline(navigator_.top(), online_.questionAnswered(answer == play::MsgBox::Answer::Yes));
        return;
    }
    if (name == "online_no_server" || name == "online_error" || name == "online_network_lost" ||
        name == "online_game_gone")
        return;
    if (name == "lan_car_back") {
        if (answer == play::MsgBox::Answer::Yes) {
            custom_.restoreCar();
            navigator_.request(frontend::Navigator::Move::SwitchTo, "link_selcar");
        }
        return;
    }
    if (name == "lan_no_network") {
        if (auto route = flow_.route("link_search", "back")) follow(*route);
        return;
    }
    // DISPLAY: YES keeps (and saves) the new display; NO the one before.
    if (name == "display_keep") {
        if (answer != play::MsgBox::Answer::Yes) {
            options_.windowWidth = displayBefore_.windowWidth;
            options_.windowHeight = displayBefore_.windowHeight;
            options_.fullscreen = displayBefore_.fullscreen;
            options_.widescreen = displayBefore_.widescreen;
            applyDisplay(options_);
        }
        if (saveOptions_) saveOptions_();
        return;
    }
    // CREATE NEW DRIVER: overwrite the driver of the name? NO: the name again.
    if (name == "profile_exists") {
        if (answer == play::MsgBox::Answer::Yes) {
            saveNewProfile();
        } else {
            askName(ProfileScreens::Entry::Driver);
        }
        return;
    }
    // DELETE: the profile asked about, gone.
    if (name == "profile_delete" && answer == play::MsgBox::Answer::Yes) {
        const bool done = profileActions_.remove && profileActions_.remove(deleteName_);
        if (done && core::toLower(deleteName_) == core::toLower(chosenProfile_)) chosenProfile_.clear();
        if (profileActions_.names) profiles_ = profileActions_.names();
        showMessage(done ? "profile_deleted" : "profile_delete_failed");
        return;
    }
    // The list again (built anew: its rows are the profiles there are now).
    if (name == "profile_deleted" || name == "profile_delete_failed") {
        stale_.insert("driver");
        navigator_.request(frontend::Navigator::Move::Reopen, "driver");
        return;
    }
    // GO TO EVENT?: the days pass up to the event's.
    if (name == "career_go_to_event" && answer == play::MsgBox::Answer::Yes && career_.calendar()) {
        meetingEvent_ = career_.calendar()->goToEvent();
        if (meetingEvent_ >= 0 && career_.career()) events_.begin(*career_.career(), meetingEvent_);
    }
    // ENTER's fee box answered YES: entered; the drivers or the cars next.
    if (name == "career_enter_fee") {
        if (answer == play::MsgBox::Answer::Yes) {
            if (auto route = flow_.route("cmsatmeeting", events_.enter() ? "drivers" : "cars")) follow(*route);
        }
        return;
    }
    // Leaving the event: closed (and the respect it costs), the calendar.
    if ((name == "career_leave_event" || name == "career_leave_special") && answer == play::MsgBox::Answer::Yes) {
        events_.leave();
    }
    // The betting slip's "Place Bet?": the stake taken, back to the grid.
    if (name == "career_slip_ask") {
        if (answer == play::MsgBox::Answer::Yes) {
            gridWalk_.placeSlip();
            if (auto route = flow_.route("cmsbet", "back")) follow(*route);
            gridWalk_.slipClosed(window("cmsgridwalk"));
        }
        return;
    }
    // The purchase's "Buy this car for": bought, "Car purchased".
    if (name == "career_buy_ask") {
        if (answer == play::MsgBox::Answer::Yes && !navigator_.top().empty() && dealer_.buy(window(navigator_.top())))
            showMessage("career_buy_done");
        return;
    }
    // "Car purchased": the SELECT that closes it is the showroom's too
    // (the game's box does not hold the press), which leaves to the hub,
    // saved.
    if (name == "career_buy_done") {
        const std::string top = navigator_.top();
        dealer_.closeBuy();
        if (auto route = flow_.route(top, "leave")) follow(*route);
        if (career_.career()) career_.career()->moneyChangedSinceMark();
        if (!career_.save()) showMessage("save_failed");
        return;
    }
    // The workshop's "Repair this car for": charged and repaired.
    if (name == "career_workshop_repair") {
        if (answer == play::MsgBox::Answer::Yes && !navigator_.top().empty()) dealer_.repair(window(navigator_.top()));
        return;
    }
    // The tuning shop's pack bought: the car's menu shows it, the shop
    // closes (a prototype now: the game's box).
    if (name == "career_shop_buy") {
        if (answer == play::MsgBox::Answer::Yes) {
            const bool prototype = shop_.buy();
            carMenu_.refresh(window("carsel"));
            navigator_.request(frontend::Navigator::Move::Close);
            if (prototype) showMessage("career_now_prototype");
        }
        return;
    }
    // A part bought: fitted, back to the categories (the power again).
    if (name == "career_part_buy") {
        if (answer == play::MsgBox::Answer::Yes) {
            parts_.buy();
            parts_.closeMakers(window("carsel"));
            navigator_.request(frontend::Navigator::Move::Replace, "tuningmenu");
        }
        return;
    }
    // PAINT's boxes: the paint bought, the changes lost, a rim colour bought.
    if (name == "career_paint_ask") {
        const std::string top = navigator_.top();
        if (paint_.answer(answer == play::MsgBox::Answer::Yes) == CareerPaintShop::Choice::Go && !top.empty()) {
            paint_.close(window("carsel"));
            if (auto r = flow_.route(top, paint_.go())) follow(*r);
        }
        return;
    }
    // A styling purchase: kept (back to the parent), or a NO.
    if (name == "career_style_buy") {
        const std::string top = navigator_.top();
        const CareerStylingShop::Choice c = styling_.answer(answer == play::MsgBox::Answer::Yes);
        const char* route = c == CareerStylingShop::Choice::Done   ? "done"
                            : c == CareerStylingShop::Choice::Back ? "back"
                                                                   : nullptr;
        if (route && !top.empty()) {
            if (top == "neonmenu") stale_.insert(top);
            const frontend::Flow::Entry* e = flow_.window(top);
            styling_.close(e ? core::toLower(e->get("kind")) : std::string(), window("carsel"));
            if (auto r = flow_.route(top, route)) follow(*r);
        }
        return;
    }
    // The crew's scheme saved (the profile's), or applied to the car (paid).
    if (name == "career_scheme_ask") {
        if (answer != play::MsgBox::Answer::Yes) return;
        const std::string top = navigator_.top();
        if (scheme_.answer(true) && !career_.saveCrewScheme(CareerSchemeScreen::toBytes(scheme_.crew())))
            showMessage("save_failed");
        window("carsel").screen().setText("FRAME_CASH",
                                          careerMoney(career_.career() ? career_.career()->state().player.money : 0));
        if (!top.empty()) {
            if (auto r = flow_.route(top, "back")) follow(*r);
        }
        return;
    }
    // The gear ratios bought ($500, their own box).
    if (name == "career_gears_ask") {
        if (answer == play::MsgBox::Answer::Yes) {
            parts_.buyGears();
            parts_.closeMakers(window("carsel"));
            navigator_.request(frontend::Navigator::Move::Replace, "tuningmenu");
        }
        return;
    }
    // A J1CustomCars gearbox variant bought and fitted: its gear ratios next.
    if (name == "career_gearbox_buy") {
        if (answer == play::MsgBox::Answer::Yes) {
            parts_.buyGearbox();
            if (auto route = flow_.route("performtype", "gears")) follow(*route);
        }
        return;
    }
    // A part taken off (no refund): back to the categories.
    if (name == "career_part_remove") {
        if (answer == play::MsgBox::Answer::Yes) {
            parts_.remove();
            navigator_.request(frontend::Navigator::Move::Replace, "tuningmenu");
        }
        return;
    }
    // "Buy this phone for": bought, the choice closes.
    if (name == "career_phone_buy") {
        if (answer == play::MsgBox::Answer::Yes) {
            phone_.buy();
            navigator_.request(frontend::Navigator::Move::Close);
        }
        return;
    }
    // Hosting: "Create event": made, and the meeting on its day.
    if (name == "career_host_create") {
        if (answer == play::MsgBox::Answer::Yes && career_.career()) {
            const int slot = host_.create();
            if (slot >= 0) {
                meetingEvent_ = slot;
                events_.begin(*career_.career(), slot);
                if (auto route = flow_.route("cmshostmeetingsummary", "created")) follow(*route);
            }
        }
        return;
    }
    // A car's menu: repaired (the menu again); sold (back to the collection).
    if (name == "career_carmenu_repair") {
        if (answer == play::MsgBox::Answer::Yes && !navigator_.top().empty()) carMenu_.repair(window(navigator_.top()));
        return;
    }
    if (name == "career_carmenu_sell") {
        if (answer == play::MsgBox::Answer::Yes) {
            carMenu_.sell();
            if (auto route = flow_.route("carsel", "sold")) follow(*route);
        }
        return;
    }
    // The leader's scene: its questions answered; its notes closed.
    if (name == "career_bet_ask") {
        if (!navigator_.top().empty()) betScene_.answer(window(navigator_.top()), answer == play::MsgBox::Answer::Yes);
        return;
    }
    // Leaving the grid: the race goes on without the player (Open: the
    // game judges it; the port closes the event as leaving the meeting).
    if (name == "career_championship_leave" && answer == play::MsgBox::Answer::Yes) {
        events_.giveUpChampionship();
        gridWalk_.close();
    }
    if (name == "career_grid_leave" && answer == play::MsgBox::Answer::Yes) {
        events_.leave();
        gridWalk_.close();
    }
    // A pink slip: YES to its warning readies; its result's OK in the lobby
    // leaves the session (one race a session).
    if (name == "online_pinkslip_warning") {
        if (answer == play::MsgBox::Answer::Yes) careerSetUp_.toggleReady();
        return;
    }
    if ((name == "online_pinkslip_won" || name == "online_pinkslip_lost") && lan_.inSession()) {
        followLan(navigator_.top(), lan_.leave());
        return;
    }
    if (name == "online_career_repair" && answer == play::MsgBox::Answer::Yes && !navigator_.top().empty()) {
        careerSetUp_.repair(window(navigator_.top()));
        return;
    }
    // A car repaired before it races.
    if (name == "career_repair" && answer == play::MsgBox::Answer::Yes && !navigator_.top().empty()) {
        events_.repair(window(navigator_.top()));
        return;
    }
    // NEW GAME confirmed: the career begins again.
    if (name == "career_new_game" && answer == play::MsgBox::Answer::Yes) calendarOpened_ = false;
    if (name == "career_new_game" && answer == play::MsgBox::Answer::Yes) {
        career_.newGame();
        if (career_.career()) events_.beginIntro(*career_.career());
    }
    // Leaving the career: saved first (SAVING..., then the main menu).
    if (name == "career_leave" && answer == play::MsgBox::Answer::Yes) {
        savePending_ = careerSavePending_ = careerLeaving_ = true;
    }
    // AUTO-MOD CAR?: the car screen takes the answer.
    if (name == "custom_automod" && !navigator_.top().empty()) {
        followCustom(navigator_.top(),
                     custom_.answerMod(window(navigator_.top()), answer == play::MsgBox::Answer::Yes));
        return;
    }
    if (auto route = flow_.route(name, word)) follow(*route);
}

void FrontEnd::changeLanguage(const std::string& page) {
    assets::setLanguage(assets::findLanguage(assets::loadLanguages(), options_.language));
    core::GameFiles files(settings_.gameDir);
    files.mount("scripts.dat");
    strings_ = assets::readGameText(files);  // in place: the screens hold it
    readJetText();
    movies_.setAudioTrack(assets::language().movieTrack);
    if (controls_) controls_->readText(strings_);
    // The windows read their captions as they are built: the closed ones
    // dropped, the open ones built again when they next open.
    for (auto it = windows_.begin(); it != windows_.end();) {
        if (screens_.count(it->first)) {
            stale_.insert(it->first);
            ++it;
        } else {
            it = windows_.erase(it);
        }
    }
    if (auto route = flow_.route(page, "language")) follow(*route);
}

void FrontEnd::releaseForRace() {
    // The screens' 3D views (car models, the city's map). Not the test
    // drive's (its scene steps it) or the opening's flyby map (kept so the
    // next opening turns on from where it was). The car menu's showroom
    // goes with the shops' pointers to it: no race starts from a shop, and
    // the menu makes it again as it opens.
    carMenu_.releaseView();
    lan_.releaseViews();
    preview_.forgetView();
    styling_.forgetView();
    gridWalk_.releaseViews();
    betScene_.releaseViews();
    arcade_.releaseViews();
    challenges_.releaseViews();
    for (const auto& list : modArcades_) list->releaseViews();
    custom_.releaseViews();
    events_.releaseViews();
    careerSetUp_.releaseViews();
    dealer_.releaseViews();
    dyno_.releaseViews();
    host_.releaseViews();
    info_.releaseViews();
    // Every window is kept once built, with each texture it ever showed: the
    // closed ones are dropped, as for a new language (changeLanguage).
    for (auto it = windows_.begin(); it != windows_.end();) {
        if (screens_.count(it->first) || stale_.count(it->first)) {
            ++it;
        } else {
            it = windows_.erase(it);
        }
    }
}

void FrontEnd::readJetText() {
    // The save messages' file, in the language (English's if it has none):
    // one quoted message a line, comments (#) and all, by line number.
    core::GameFiles files(settings_.gameDir);
    files.mount("scripts.dat");
    const auto read = [&](const std::string& name) {
        const auto data = files.read(name);
        return data ? assets::parseGameText(*data) : std::vector<std::string>{};
    };
    const std::string english = assets::englishLanguage().messages;
    jetText_ = read(assets::language().messages);
    if (jetText_.empty()) jetText_ = read(english);
    if (assets::language().added) assets::fillText(jetText_, read(english));
}

void FrontEnd::openProfiles(play::FrontEndWindow& w) {
    // PROFILE MANAGER (docs/formats/front-end.md, "The profile manager"):
    // CREATE NEW DRIVER, then the game's profiles; it opens on the one last
    // chosen (else the first).
    constexpr size_t kTitle = 2017;
    if (kTitle < strings_.size()) w.screen().setText("TITLE", strings_[kTitle]);
    for (const assets::UiElement& e : w.screen().window().elements) {
        if (core::toUpper(e.id).find("DATE") != std::string::npos) w.screen().setVisible(e.id, false);
    }
    frontend::Menu* menu = w.menus().find("MENU");
    if (!menu || menu->items().empty()) return;
    // CREATE NEW DRIVER: the window's own row, its caption from its language file.
    std::vector<frontend::MenuItem> items = {menu->items()[0]};
    const std::vector<std::string> own = w.screen().menuCaptions("MENU");
    std::vector<std::string> captions = {own.empty() ? std::string() : own[0]};
    items[0].caption = captions[0];
    int select = profiles_.empty() ? 0 : 1;
    // The list shows 10 at most (the game's save code reads 11).
    constexpr size_t kListed = 10;
    for (size_t i = 0; i < profiles_.size() && i < kListed; ++i) {
        frontend::MenuItem item = items[0];
        item.caption = profiles_[i];
        item.action = "profile";
        item.value = float(i);
        item.enabled = true;
        items.push_back(item);
        captions.push_back(profiles_[i]);
        if (core::toLower(profiles_[i]) == core::toLower(chosenProfile_)) select = int(i) + 1;
    }
    w.screen().setMenuItems("MENU", captions);
    menu->setItems(items);
    menu->select(select);
    if (frontend::Menu* bars = w.menus().find("BACKMENU"); bars && !bars->items().empty()) {
        std::vector<frontend::MenuItem> barItems(items.size(), bars->items()[0]);
        for (size_t i = 1; i < items.size(); ++i) w.screen().duplicateMenuItem("BACKMENU", 0);
        bars->setItems(barItems);
    }
}

void FrontEnd::stepProfiles(play::FrontEndWindow& w, frontend::UiCode code) {
    const frontend::Menu* menu = w.menus().find("MENU");
    const frontend::MenuItem* item = menu ? menu->selectedItem() : nullptr;
    if (code == frontend::UiCode::Back) {
        sounds_.play("CLICK");
        if (auto route = flow_.route(navigator_.top(), "back")) follow(*route);
        return;
    }
    // DELETE (on a profile): asked first.
    if (code == frontend::UiCode::Select3 && item && item->action == "profile") {
        sounds_.play("CLICK");
        deleteName_ = profiles_[size_t(item->value)];
        showMessage("profile_delete");
        return;
    }
    if (code != frontend::UiCode::Select || !item) return;
    // CREATE NEW DRIVER: the name first; 10 drivers are the most.
    if (item->action != "profile") {
        constexpr size_t kMostDrivers = 10;
        if (profiles_.size() >= kMostDrivers) {
            sounds_.play("CLICK");
            showMessage("profile_too_many");
            return;
        }
        sounds_.play("CLICK");
        profileScreens_.start();
        askName(ProfileScreens::Entry::Driver);
        return;
    }
    sounds_.play("CLICK");
    const std::string name = profiles_[size_t(item->value)];
    if (profileActions_.load && profileActions_.load(name)) {
        chosenProfile_ = name;
        showMessage("profile_loaded");
    } else {
        showMessage("profile_load_failed");
    }
}

void FrontEnd::askName(ProfileScreens::Entry entry, bool keepName) {
    profileScreens_.ask(entry, keepName);
    navigator_.request(frontend::Navigator::Move::Reopen, "keyboard");
}

void FrontEnd::stepCreate(const std::string& name, const std::string& kind, frontend::UiCode code) {
    // The order: the name, the logo, the phone, the crew's name, the save;
    // BACK goes the other way (the name again from the logo, as entered).
    play::FrontEndWindow& w = window(name);
    using C = ProfileScreens::Choice;
    using E = ProfileScreens::Entry;
    const auto go = [&](const std::string& to) { navigator_.request(frontend::Navigator::Move::SwitchTo, to); };
    if (kind == "keyboard" && profileScreens_.asking() == E::Text) {
        const C c = profileScreens_.stepKeyboard(w, code, sounds_);
        if (c == C::Back) sounds_.play("CLICK");
        if (c == C::Illegal) {
            showMessage("profile_illegal_name");
            return;
        }
        if (c == C::Done) online_.edited(profileScreens_.text());
        if (c == C::Back || c == C::Done) go(online_.keyboardReturn());
        return;
    }
    if (kind == "keyboard") {
        const C c = profileScreens_.stepKeyboard(w, code, sounds_);
        const bool driver = profileScreens_.asking() == E::Driver;
        if (c == C::Back) {
            sounds_.play("CLICK");
            go(driver ? "driver" : "cmsmobilechoose");
        } else if (c == C::Illegal) {
            showMessage("profile_illegal_name");
        } else if (c == C::Done) {
            go(driver ? "cmschooselogo" : "saveprofile");
        }
    } else if (kind == "chooselogo") {
        const C c = profileScreens_.stepLogo(w, code);
        if (c != C::None) sounds_.play("CLICK");
        if (c == C::Back) askName(E::Driver, true);
        if (c == C::Done) go("cmsmobilechoose");
    } else if (kind == "choosephone") {
        const C c = profileScreens_.stepPhone(w, code);
        if (c != C::None) sounds_.play("CLICK");
        if (c == C::Back) go("cmschooselogo");
        if (c == C::Done) askName(E::Crew);
    }
}

void FrontEnd::saveNewProfile() {
    // A new profile's arcade: as fresh progress leaves it (the first
    // series' races 1-4 open, their cars and routes unlocked).
    game::ArcadeProgress fresh(arcade_.races());
    assets::ArcadeSave save;
    fresh.store(save);
    const std::vector<std::string> carTable = assets::readNumberedList("car-table.toml");
    const std::vector<std::string> routeTable = assets::readRouteList();
    game::ArcadeUnlocks(fresh, arcade_.races()).store(save, carTable, routeTable);
    const std::string& name = profileScreens_.name();
    // ... and its career, as the game's driver save resets one.
    const std::vector<uint8_t> career =
        career_.newProfileCareer(name, {profileScreens_.crew(), profileScreens_.logo()}, profileScreens_.phone());
    if (profileActions_.create && profileActions_.create(name, profileScreens_.crew(), profileScreens_.logo(),
                                                         profileScreens_.phone(), save, career)) {
        chosenProfile_ = name;
        if (profileActions_.names) profiles_ = profileActions_.names();
        showMessage("profile_saved");
    } else {
        showMessage("profile_save_failed");
    }
}

void FrontEnd::setShiftHeld(bool held) {
    if (messageBox_ || navigator_.top().empty()) return;
    const frontend::Flow::Entry* e = flow_.window(navigator_.top());
    if (!e || core::toLower(e->get("kind")) != "keyboard") return;
    profileScreens_.setShiftHeld(window(navigator_.top()), held, sounds_);
}

FrontEnd::TextEntry FrontEnd::textEntry() const {
    if (messageBox_ || navigator_.top().empty()) return {};
    const frontend::Flow::Entry* e = flow_.window(navigator_.top());
    if (!e || core::toLower(e->get("kind")) != "keyboard") return {};
    TextEntry entry{true, profileScreens_.masked()};
    const auto it = windows_.find(core::toLower(navigator_.top()));
    if (it != windows_.end() && it->second) {
        if (const auto d = it->second->screen().textPlace(profileScreens_.textElement()))
            entry.place = {d->x, d->y, d->w, d->h};
    }
    return entry;
}

void FrontEnd::type(char c) {
    // Only the name keyboard takes typed keys, and not under a message.
    if (!textEntry().open) return;
    if (c == '\n') {
        // The system keyboard's Enter: DONE, as chosen on the screen.
        profileScreens_.focusDone();
        stepCreate(navigator_.top(), "keyboard", frontend::UiCode::Select);
        return;
    }
    profileScreens_.type(window(navigator_.top()), c, sounds_);
}

void FrontEnd::openTutorial(play::FrontEndWindow& w) {
    // SHOWOFF TUTORIAL VIDEOS (docs/formats/movies.md, "The Show Off
    // tutorials"): it opens on WHAT IS SHOWOFF?, playing it, looped, at the
    // SFX volume.
    if (frontend::Menu* menu = w.menus().find("MENU")) menu->select(0);
    // COVER is never drawn: the game shows it and hides it again at once.
    w.screen().setVisible("COVER", false);
    playTutorial(w, "what");
}

void FrontEnd::playTutorial(play::FrontEndWindow& w, const std::string& item) {
    std::string movie = item == "boot" ? "bootleg" : item == "what" ? "whatis" : item;
    // Spanish has its own WHAT IS SHOWOFF? (when the install has it).
    if (item == "what" && assets::language().id == "spanish") {
        if (core::GameFiles(settings_.gameDir).findLayered("movies/whatis_spanish.bik")) movie = "whatis_spanish";
    }
    movies_.stop();  // from its start, the same one too
    w.setMovie("MOVIE", movie, true);
    audio_.setMovieVolume(options_.sfx);
}

void FrontEnd::stepTutorial(play::FrontEndWindow& w, frontend::UiCode code) {
    if (code != frontend::UiCode::Select && code != frontend::UiCode::Back) return;
    const frontend::Menu* menu = w.menus().find("MENU");
    const frontend::MenuItem* item = menu ? menu->selectedItem() : nullptr;
    const std::string action = item ? core::toLower(item->action) : std::string();
    sounds_.play("CLICK");
    if (code == frontend::UiCode::Select && !action.empty() && action != "done") {
        playTutorial(w, action);
        return;
    }
    // DONE or BACK: back where it was asked (the arcade's race then loads;
    // the movie stops as the window closes).
    if (!tutorialReturn_.empty()) navigator_.request(frontend::Navigator::Move::SwitchTo, tutorialReturn_);
}

void FrontEnd::followCustom(const std::string& name, CustomScreens::Choice c) {
    using C = CustomScreens::Choice;
    switch (c) {
        case C::None:
            return;
        case C::Locked:
            sounds_.play("NO");
            return;
        case C::AskMod:
            sounds_.play("CLICK");
            showMessage("custom_automod");
            return;
        default:
            break;
    }
    sounds_.play("CLICK");
    const char* action = c == C::Back ? "back" : c == C::Go ? "go" : "select";
    if (auto route = customRoute(name, action)) follow(*route);
}

std::optional<frontend::Flow::Route> FrontEnd::customRoute(const std::string& name, const std::string& action) const {
    // An online career game's setup: on to its drivers or cars.
    if (custom_.shared() && careerSession() && action == "go") {
        frontend::Flow::Route r;
        r.target = careerSetUp_.entryWindow();
        return r;
    }
    if (custom_.shared() && lan_.online()) {
        if (auto route = flow_.route(name, "online_" + action)) return route;
    }
    if (custom_.shared()) {
        if (auto route = flow_.route(name, "lan_" + action)) return route;
    }
    if (custom_.players() > 1) {
        if (auto route = flow_.route(name, "split_" + action)) return route;
    }
    return flow_.route(name, action);
}

bool FrontEnd::careerSession() const {
    return lan_.online() && lan_.inSession() && online_.careerGame();
}

std::string FrontEnd::sessionWindow() const {
    // An online career game's (docs/formats/front-end.md, "Online career"):
    // the race type in place of the car group, its set-up in place of the
    // car choice.
    const std::string want = lan_.stageWindow();
    if (!careerSession()) return want;
    if (want == "instant_manu") return "instant_seltype";
    if (want == "link_selcar") return careerSetUp_.entryWindow();
    return want;
}

void FrontEnd::watchStake(const std::vector<net::lan::SessionEvent>& events) {
    using K = net::lan::SessionEvent::Kind;
    const net::lan::LanSession* session = lan_.session();
    for (const net::lan::SessionEvent& e : events) {
        const bool mine = e.machine == net::lan::LanTransport::kThisMachine;
        if (e.kind == K::Finished && mine && e.index == 0 && e.value == 1) pinkWatch_.finishedFirst = true;
        if (e.kind == K::Ended) pinkWatch_.hostLeft = true;
        if (e.kind == K::PlayerLeft && !mine) {
            const net::lan::SessionPlayer* p = session ? session->player(e.machine, e.index) : nullptr;
            if (!p || !(p->values.finished && p->values.place == 1)) pinkWatch_.leaverUnplaced = true;
            if (!e.timedOut) pinkWatch_.opponentQuit = true;
        }
    }
}

game::career::StakeFacts FrontEnd::stakeFacts() const {
    game::career::StakeFacts f;
    f.hosting = pinkWatch_.hosting;
    f.finishedFirst = pinkWatch_.finishedFirst;
    f.opponentLeftUnfinished = pinkWatch_.leaverUnplaced;
    f.opponentQuit = pinkWatch_.opponentQuit;
    f.hostLeft = pinkWatch_.hostLeft;
    return f;
}

void FrontEnd::settleStake(game::career::StakeResult result, const char* how) {
    using R = game::career::StakeResult;
    careerSetUp_.settle(result);
    career_.save();
    core::logInfo(std::string("online pink slip: ") +
                  (result == R::Won    ? "won"
                   : result == R::Lost ? "lost"
                                       : "a draw") +
                  how);
}

void FrontEnd::settleStakeInLobby() {
    // Back in the lobby (the rules: game::career::stakeResult); then the box,
    // the save and the session left.
    using R = game::career::StakeResult;
    const net::lan::LanSession* session = lan_.session();
    if (!session) return;
    game::career::StakeFacts f = stakeFacts();
    f.inLobby = true;
    f.players = int(session->players().size());
    for (const net::lan::SessionPlayer& p : session->players()) {
        (p.mine() ? f.ownPoints : f.otherPoints) = p.values.points;
    }
    const R result = game::career::stakeResult(f);
    settleStake(result, "");
    if (result == R::Draw) {
        followLan(navigator_.top(), lan_.leave());
        return;
    }
    showMessage(result == R::Won ? "online_pinkslip_won" : "online_pinkslip_lost");
}

void FrontEnd::settleStakeOnLeave() {
    // The race left before the lobby.
    using R = game::career::StakeResult;
    const R result = game::career::stakeResult(stakeFacts());
    settleStake(result, " (the race left)");
    stakeBox_ = result == R::Won ? "online_pinkslip_won" : "online_pinkslip_lost";
}

void FrontEnd::openCareerType(play::FrontEndWindow& w) {
    // No SOLO on a session; a team race only RACE; SPRINT with four
    // entries at most (every machine's crew mates counted). Each erased row
    // takes a bar with it: CRUISE the first, the others the last.
    const net::lan::LanSession* session = lan_.session();
    if (!session) return;
    const int team = online_.careerSettings().team;
    for (const char* alone : {"solo", "freeroam"})
        if (w.eraseMenuItem("MENU", alone)) w.eraseLastMenuItem("BACKMENU");
    if (team > 1 && w.eraseMenuItem("MENU", "cruise")) w.eraseMenuItemAt("BACKMENU", 0);
    if ((team > 1 || session->players().size() > size_t(net::lan::LanSession::kSprintRacers)) &&
        w.eraseMenuItem("MENU", "sprint"))
        w.eraseLastMenuItem("BACKMENU");
    // A Show Off is not raced over the network yet: its row stays, greyed.
    if (frontend::Menu* menu = w.menus().find("MENU")) {
        if (const int i = menu->find("cruise"); i >= 0) menu->setEnabled(i, false);
        if (const frontend::MenuItem* item = menu->selectedItem(); item && !item->enabled) menu->select(0);
    }
    careerTypeSent_ = -1;
    if (!lan_.hosting()) {
        // A client waits ("please wait...").
        w.screen().setText("INSTRUCTION", strings_.size() > 1551 ? strings_[1551] : std::string());
        for (const char* id : {"SEL_TEXT", "SELECTA"}) w.screen().setVisible(id, false);
        return;
    }
    stepCareerType(w, CustomScreens::Choice::None);
}

void FrontEnd::stepCareerType(play::FrontEndWindow& w, CustomScreens::Choice c) {
    net::lan::LanSession* session = lan_.session();
    frontend::Menu* menu = w.menus().find("MENU");
    if (!session || !menu) return;
    if (!lan_.hosting()) {
        // The host's type highlighted (and its setup pages).
        const net::lan::CareerRaceType type = net::lan::careerRaceType(session->setUp().carGroup);
        custom_.followType(w, type == net::lan::CareerRaceType::Sprint    ? game::CustomType::Sprint
                              : type == net::lan::CareerRaceType::ShowOff ? game::CustomType::ShowOff
                                                                          : game::CustomType::Race);
        return;
    }
    // The host's type, sent as it opens and as it is chosen: the row's value
    // (0 race, 1 sprint, 2 Show Off). (The original's opening sends the
    // row's index instead, which a client reads as another type when
    // SPRINT is erased but SHOWOFF kept; Engstrom sends the value both
    // times.)
    const frontend::MenuItem* item = menu->selectedItem();
    if (!item) return;
    const int value = int(item->value);
    if (careerTypeSent_ < 0 || (c == CustomScreens::Choice::Enter && value != careerTypeSent_)) {
        careerTypeSent_ = value;
        session->setCarGroup(value);
    }
}

void FrontEnd::followLan(const std::string& name, const LanScreens::Ask& ask) {
    if (ask.closeMessage) closeMessage();
    if (!ask.message.empty()) showMessage(ask.message);
    if (!ask.window.empty() && ask.window != navigator_.top())
        navigator_.request(frontend::Navigator::Move::SwitchTo, ask.window);
    if (!ask.route.empty()) {
        if (auto route = flow_.route(name, ask.route)) follow(*route);
    }
}

void FrontEnd::followOnline(const std::string& name, const OnlineScreens::Ask& ask) {
    if (ask.keyboard) {
        // The keyboard for the field, back to the window after.
        const OnlineScreens::Field& f = online_.editing();
        using K = OnlineScreens::Field::Kind;
        ProfileScreens::TextEntry entry;
        entry.title = f.kind == K::Domain         ? assets::portText("online.server_title")
                      : f.title < strings_.size() ? strings_[f.title]
                                                  : std::string();
        entry.text = f.text;
        entry.most = f.most;
        entry.masked = f.kind == K::Password;
        entry.checkWords = f.kind == K::Nick;
        entry.symbols = f.kind != K::Domain;
        entry.allowed = [kind = f.kind](char c, bool first) {
            const unsigned char u = static_cast<unsigned char>(c);
            if (kind == K::Domain) return std::isalnum(u) || c == '.' || c == '-';
            // The original's: printable ASCII but ! , and \, a space in the
            // nickname only; none of @ + : # first.
            if (u < 0x20 || u >= 0x7f || c == '!' || c == ',' || c == '\\') return false;
            if (c == ' ' && kind != K::Nick) return false;
            return !(first && std::string("@+:#").find(c) != std::string::npos);
        };
        profileScreens_.askText(std::move(entry));
        navigator_.request(frontend::Navigator::Move::SwitchTo, "keyboard");
        return;
    }
    LanScreens::Ask lan;
    lan.route = ask.route;
    lan.message = ask.message;
    lan.closeMessage = ask.closeMessage;
    lan.window = ask.window;
    followLan(name, lan);
}

void FrontEnd::onlineUpdate(float seconds) {
    const OnlineScreens::Ask ask = online_.update(seconds);
    if (raceWanted_) return;
    followOnline(navigator_.top(), ask);
}

void FrontEnd::addServerRow(play::FrontEndWindow& w) {
    // Engstrom's SERVER row on LOGON: the servers' domain, typed.
    frontend::Menu* menu = w.menus().find("MENU");
    if (!menu) return;
    std::vector<frontend::MenuItem> items = menu->items();
    std::vector<std::string> captions = w.screen().menuCaptions("MENU");
    const std::string caption = assets::portText("online.server") + ": " +
                                (online_.domain().empty() ? assets::portText("online.no_server") : online_.domain());
    const int at = menu->find("server");
    if (at >= 0) {
        captions.resize(std::max(captions.size(), size_t(at) + 1));
        captions[size_t(at)] = caption;
        w.screen().setMenuItems("MENU", captions);
        return;
    }
    frontend::MenuItem row;
    row.action = "server";
    items.push_back(row);
    captions.resize(std::max(captions.size(), items.size() - 1));
    captions.push_back(caption);
    w.screen().setMenuItems("MENU", captions);
    menu->setItems(items);
    if (frontend::Menu* bars = w.menus().find("BACKMENU"); bars && !bars->items().empty()) {
        std::vector<frontend::MenuItem> barItems = bars->items();
        w.screen().duplicateMenuItem("BACKMENU", barItems.size() - 1);
        barItems.push_back(barItems.back());
        bars->setItems(barItems);
    }
}

void FrontEnd::lanEvents(const std::vector<net::lan::SessionEvent>& events) {
    if (careerSetUp_.staked()) watchStake(events);
    online_.sessionEvents(events, lan_.race() ? lan_.race()->type : std::string());
    const LanScreens::Ask ask = lan_.events(events);
    // In a race: the race says it (play::TrackSession::lanEvents).
    if (raceWanted_) return;
    followLan(navigator_.top(), ask);
}

frontend::UiCode FrontEnd::stepLan(frontend::UiCode code) {
    // The windows of a session (docs/formats/front-end.md, "LAN").
    static const std::set<std::string> kSessionWindows = {"link_lobby",
                                                          "instant_manu",
                                                          "instant_seltype",
                                                          "instant_setup",
                                                          "instant_selcar",
                                                          "link_selcar",
                                                          "custom_loader",
                                                          OnlineCareerSetUp::kDrivers,
                                                          OnlineCareerSetUp::kCars,
                                                          OnlineCareerSetUp::kLoad,
                                                          OnlineCareerSetUp::kGrid};
    // PLAYERS and FRIENDS opened over the session follow it too.
    static const std::set<std::string> kOverSession = {"online_players", "online_player_options", "online_friends",
                                                       "online_friend_options"};
    const std::string top = navigator_.top();
    const bool over = kOverSession.count(top) && online_.overSession();
    if (!lan_.inSession() || navigator_.pending() || raceWanted_ || afterRace_ ||
        (!kSessionWindows.count(top) && !over))
        return code;
    if (over) {
        // Back to the session's window when its stage moves on (BACK and the
        // rows are the window's own).
        const std::string want = sessionWindow();
        if (!want.empty() && want != online_.socialReturn() &&
            !(want == "link_selcar" && online_.socialReturn() == "instant_selcar") &&
            (want == "link_lobby" || want == "custom_loader" || !lan_.hosting())) {
            if (navigator_.message()) closeMessage();
            online_.socialFrom("");
            navigator_.request(frontend::Navigator::Move::SwitchTo, want);
            return frontend::UiCode::None;
        }
        return code;
    }
    // Every machine on its stage's window (a question up goes). The host's
    // own screens set the stage as they fill: it follows only the lobby
    // (everyone taken back) and the launch, which the session makes.
    std::string want = sessionWindow();
    if (lan_.hosting() && want != "link_lobby" && want != "custom_loader") want.clear();
    // (The career's set-up: any of its windows is the stage's.)
    const bool fits = want == top || (want == "link_selcar" && top == "instant_selcar") ||
                      (OnlineCareerSetUp::isSetUpWindow(want) && OnlineCareerSetUp::isSetUpWindow(top));
    if (!want.empty() && !fits) {
        if (messageName_.rfind("lan_", 0) == 0 || messageName_.rfind("online_career_repair", 0) == 0 ||
            (messageName_.rfind("online_pinkslip_", 0) == 0 && messageName_ != "online_pinkslip_won" &&
             messageName_ != "online_pinkslip_lost"))
            closeMessage();
        navigator_.request(frontend::Navigator::Move::SwitchTo, want);
        return frontend::UiCode::None;
    }
    if (navigator_.message()) return code;
    // BACK: leave? (CHANGE CAR's car screen: BACK OUT?)
    if (code == frontend::UiCode::Back && top != "custom_loader") {
        sounds_.play("CLICK");
        showMessage(top == "instant_selcar" ? std::string("lan_car_back") : lan_.askLeave());
        return frontend::UiCode::None;
    }
    // A client's group and setup follow the host: its keys move nothing.
    if (!lan_.hosting() && (top == "instant_manu" || top == "instant_seltype" || top == "instant_setup"))
        return frontend::UiCode::None;
    return code;
}

void FrontEnd::greySplit(play::FrontEndWindow& w) {
    frontend::Menu* menu = w.menus().find("MENU");
    if (!menu) return;
    const int split = menu->find("split");
    if (split < 0) return;
    const bool possible = devices_ && input::splitScreenPossible(*devices_);
    menu->setEnabled(split, possible);
    // Greyed, the selection moves off it.
    if (!possible && menu->selected() == split) menu->select(split + 1 < int(menu->items().size()) ? split + 1 : 0);
}

void FrontEnd::splitPlayersInput() {
    // Each player's UI map on their own devices: before player 2 claims a
    // pad, player 1's are all of them (as the menus').
    if (!uiControls_ || !devices_) return;
    const std::vector<input::ActionMap> maps = uiControls_();
    const auto [first, second] = input::splitSeats(*devices_, splitPad_);
    splitUi_[0] = std::make_unique<input::Actions>(maps, "UI", splitPad_ >= 0 ? first : input::Seat{});
    splitUi_[1] = splitPad_ >= 0 ? std::make_unique<input::Actions>(maps, "UI", second) : nullptr;
    for (size_t p = 0; p < 2; ++p) {
        if (!splitUi_[p]) continue;
        splitUi_[p]->update(*devices_, 0.0);
        splitKeys_[p].holdAll(*splitUi_[p]);  // the START that joined is not a READY
        splitInput_[p] = {};
    }
}

void FrontEnd::stepSplitCar(play::FrontEndWindow& w) {
    if (!devices_) return;
    // PRESS START: player 2 claims a pad.
    if (splitPad_ < 0) {
        const int pad = input::splitClaim(*devices_);
        if (pad >= 0) {
            splitPad_ = pad;
            sounds_.play("CLICK");
            custom_.setSecondJoined(w, true);
            splitPlayersInput();
            core::logInfo("split screen: player 2 on pad " + std::to_string(pad));
            return;
        }
    } else if (size_t(splitPad_) >= devices_->gamepads.size()) {
        // Player 2's pad unplugged: their half covered again.
        splitPad_ = -1;
        custom_.setSecondJoined(w, false);
        splitPlayersInput();
        return;
    }
    if (!splitUi_[0]) splitPlayersInput();
    constexpr float kStep = 1.0f / 60.0f;
    for (int p = 0; p < 2; ++p) {
        if (!splitUi_[size_t(p)]) continue;
        splitUi_[size_t(p)]->update(*devices_, kStep);
        const frontend::UiCode code =
            splitInput_[size_t(p)].step(splitKeys_[size_t(p)].read(*splitUi_[size_t(p)]), kStep);
        if (code == frontend::UiCode::None) continue;
        const CustomScreens::Choice c = custom_.stepSplitCar(w, p, code, sounds_);
        if (c == CustomScreens::Choice::SecondLeft) {
            splitPad_ = -1;
            custom_.setSecondJoined(w, false);
            splitPlayersInput();
            return;
        }
        if (c == CustomScreens::Choice::Locked) sounds_.play("NO");
        if (c == CustomScreens::Choice::Back || c == CustomScreens::Choice::Go) {
            if (c == CustomScreens::Choice::Back) splitPad_ = -1;
            const std::string& name = navigator_.top();
            if (auto route = customRoute(name, c == CustomScreens::Choice::Back ? "back" : "go")) follow(*route);
            return;
        }
    }
}

void FrontEnd::applyCheat(const std::string& effect) {
    // The game's cheat table (config/cheats.toml): the career ones on the
    // profile's career (game::career::cheatMoney...), win-all for the arcade
    // for this run, unlock-arcade below; "all" the arcade's and the career's.
    namespace gc = game::career;
    if (effect == "money") career_.cheat([](gc::Career& c, const std::string&) { gc::cheatMoney(c); });
    if (effect == "respect") career_.cheat([](gc::Career& c, const std::string&) { gc::cheatRespect(c); });
    if (effect == "all-cars") career_.cheat([](gc::Career& c, const std::string&) { gc::cheatAllCars(c); });
    if (effect == "full-crew") career_.cheat([](gc::Career& c, const std::string& n) { gc::cheatFullCrew(c, n); });
    if (effect == "win-all") {
        arcade_.setWinAll();
        challenges_.setWinAll();
        for (const auto& list : modArcades_) list->setWinAll();
        events_.setWinAll();
    }
    if (effect == "all") career_.cheat([](gc::Career& c, const std::string& n) { gc::cheatAll(c, n); });
    if (effect == "unlock-cars") career_.cheat([](gc::Career& c, const std::string&) { gc::cheatShowroom(c); });
    if (effect != "unlock-arcade" && effect != "all") return;
    // unlock-arcade: every race, car and route of the arcade unlocked, both
    // special series open (the game's unlock-all); saved with the progress.
    arcade_.progress()->unlockAll();
    assets::ArcadeSave save = arcadeSave_ ? *arcadeSave_ : assets::ArcadeSave{};
    save.carLocked.assign(53, false);
    save.locationLocked.assign(109, false);
    arcadeSave_ = save;
    custom_.setSave(&*arcadeSave_);
    saveArcadeProgress();
}

bool FrontEnd::saveArcadeProgress() {
    // The progress, and what it has unlocked over what the save had
    // (docs/formats/saves.md, "The port").
    if (!saveProgress_) return false;
    assets::ArcadeSave save = arcadeSave_ ? *arcadeSave_ : assets::ArcadeSave{};
    arcade_.progress()->store(save);
    const std::vector<std::string> carTable = assets::readNumberedList("car-table.toml");
    const std::vector<std::string> routeTable = assets::readRouteList();
    const game::ArcadeUnlocks unlocks =
        arcadeSave_ ? game::ArcadeUnlocks(*arcade_.progress(), arcade_.races(), *arcadeSave_, carTable, routeTable)
                    : game::ArcadeUnlocks(*arcade_.progress(), arcade_.races());
    unlocks.store(save, carTable, routeTable);
    arcadeSave_ = save;
    custom_.setSave(&*arcadeSave_);
    return saveProgress_(save);
}

void FrontEnd::loadArcadeSave(const assets::ArcadeSave& save) {
    if (!arcade_.progress()->load(save)) {
        core::logWarning("arcade progress: the save's series are not arcaderaces.txt's");
        return;
    }
    arcadeSave_ = save;
    custom_.setSave(&*arcadeSave_);
    core::logInfo("arcade progress: from the game's profile");
}

void FrontEnd::follow(const frontend::Flow::Route& route) {
    switch (route.kind) {
        case frontend::Flow::Route::Kind::Move:
            navigator_.request(route.move, route.target);
            break;
        case frontend::Flow::Route::Kind::Message:
            showMessage(route.target);
            break;
        case frontend::Flow::Route::Kind::Quit:
            quit_ = true;
            break;
    }
}

void FrontEnd::switchToSoundtrack() {
    // docs/formats/career.md, "The workshop": the menu music fading out; with
    // MUSIC on, the playlist's next track if none plays, fading in to MUSIC.
    audio_.fadeMusicShare(0.0f);
    if (!music_ || options_.music <= 0.0f) return;
    if (music_->current() < 0) {
        soundtrackLevel_ = 0.0f;
        music_->setPlaylist(options_.soundtracksOff);
        music_->next();
    }
    soundtrackTarget_ = 1.0f;
}

void FrontEnd::restoreMenuMusic() {
    soundtrackTarget_ = 0.0f;
    audio_.fadeMusicShare(1.0f);
}

void FrontEnd::stepSoundtrack(float seconds) {
    audio_.stepMusic(seconds);  // the menu music's fade
    // 0.12 of the way a 1/60 s tick; faded out, the track stops; a track
    // that ends goes on to the next.
    if (!music_ || (soundtrackLevel_ == 0.0f && soundtrackTarget_ == 0.0f)) return;
    for (soundtrackClock_ += seconds; soundtrackClock_ >= 1.0 / 60.0; soundtrackClock_ -= 1.0 / 60.0) {
        soundtrackLevel_ += (soundtrackTarget_ - soundtrackLevel_) * 0.12f;
        if (soundtrackTarget_ == 0.0f && soundtrackLevel_ <= 0.001f) {
            soundtrackLevel_ = 0.0f;
            music_->stop();
            break;
        }
        if (std::abs(soundtrackTarget_ - soundtrackLevel_) <= 0.001f) soundtrackLevel_ = soundtrackTarget_;
    }
    music_->setVolume(options_.music * soundtrackLevel_);
    if (music_->update() && soundtrackTarget_ > 0.0f) music_->next();
}

void FrontEnd::step(frontend::UiCode code, const frontend::UiKeys& held, bool anyPressed, bool anyHeld, float seconds) {
    static core::Section& sounds = core::section("menu step: sounds");
    static core::Section& navigator = core::section("menu step: navigator");
    static core::Section& windowStep = core::section("menu step: window");
    static core::Section& screenStep = core::section("menu step: screen");
    held_ = held;
    if (touchHeld_ && navigator_.top() != touchHeldWindow_) touchHeld_ = false, touchHoldSeconds_ = 0.0f;
    if (touchHeld_ || touchHoldSeconds_ > 0.0f) {
        held_.left = held_.left || touchHold_.left;
        held_.right = held_.right || touchHold_.right;
        if (touchHeld_) touchHeldFor_ += seconds;
        if (!touchHeld_) touchHoldSeconds_ -= seconds;
    }
    clock_ += seconds;
    if (const std::string up = navigator_.message() ? "\x01" + navigator_.top() : navigator_.top(); up != shownTop_) {
        shownTop_ = up;
        shownSince_ = clock_;
    }
    stepSoundtrack(seconds);
    {
        const core::SectionTimer timer(sounds);
        sounds_.step(seconds);
    }
    const std::string top = navigator_.top();
    {
        const core::SectionTimer timer(navigator);
        navigator_.step([&] { return top.empty() || window(top).transitions().exitDone(); });
    }
    if (navigator_.frozen()) return;
    code = stepLan(code);
    // The mods failed to load: said once the main menu is up.
    if (modsNoticeDue_ && !navigator_.message() && !navigator_.pending() && core::toLower(navigator_.top()) == "menu") {
        modsNoticeDue_ = false;
        showMessage("mods_failed");
    }
    if (navigator_.message()) {
        if (laterWindow_ == kLaterMessage) {
            if (laterDrawn_) {
                if (code == frontend::UiCode::None) code = frontend::UiCode::Select;
                laterWindow_.clear();
            } else {
                laterStepped_ = true;
            }
        }
        stepMessage(code, seconds);
        if (navigator_.message() && navigator_.message()->modal) return;
        code = frontend::UiCode::None;  // the box took it
    }
    const std::string name = navigator_.top();
    if (name.empty()) return;
    play::FrontEndWindow& w = window(name);
    // A tap's row or button, taken and shown: now chosen.
    if (!laterWindow_.empty()) {
        if (laterDrawn_) {
            if (laterWindow_ == name && code == frontend::UiCode::None && w.stillTaken(later_))
                code = frontend::UiCode::Select;
            laterWindow_.clear();
        } else {
            laterStepped_ = true;  // (the step that takes it; then a draw shows it)
        }
    }
    frontend::Menu::Step m;
    {
        const core::SectionTimer timer(windowStep);
        m = w.step(code, seconds);
    }
    lastMoved_ = m.moved || touchMoved_;
    touchMoved_ = false;
    if (lastMoved_) sounds_.play("SELECT");
    for (int i = 0; i < m.swooshes; ++i) sounds_.play("SWOOSH");
    const core::SectionTimer timer(screenStep);
    stepScreen(name, code, anyPressed, anyHeld, seconds);
}

frontend::UiKeys FrontEnd::tap(float x, float y, const std::function<std::string(const std::string&)>& promptAction,
                               float reach) {
    frontend::UiKeys keys;
    const std::string name = navigator_.top();
    if (navigator_.frozen()) return keys;
    if (clock_ - shownSince_ < kTapSettle) {
        core::logDiagnostic("touch: a tap " + std::to_string(int((clock_ - shownSince_) * 1000)) +
                            " ms after the screen changed: let go");
        return keys;
    }
    if (navigator_.message()) {
        if (!messageBox_) return keys;
        keys = messageBox_->tap(x, y, promptAction, reach);
        // YES or NO taken by the tap: chosen once shown, as a row is.
        if (keys.up || keys.down) {
            laterWindow_ = kLaterMessage;
            laterStepped_ = laterDrawn_ = false;
        }
        return keys;
    }
    if (name.empty()) return keys;
    play::FrontEndWindow& w = window(name);
    play::FrontEndWindow::Touched t = w.touched(x, y, promptAction, reach);
    // The cheats' letters: focused, or stepped from their arrows' places
    // (a tap on a letter must not ACCEPT the code).
    if (kindOf(name) == "cheats" && t.action.empty() && extras_.pointCheats(w, x, y, reach, true, sounds_)) return keys;
    // The controls page keeps its own focus: its cells and rows answer it.
    if (controls_ && t.action.empty() && kindOf(name) == "optionscontrols" &&
        controls_->point(w, t.button, true, sounds_))
        return keys;
    // A key prompt may be another window's: the overlay's, or one below
    // the top (the footer); only its prompts answer, not its rows.
    if (t.row < 0 && t.action.empty() && t.button.empty() && t.arrow == 0) {
        std::vector<std::string> others;
        if (!navigator_.overlay().empty()) others.push_back(navigator_.overlay());
        const std::vector<std::string>& stack = navigator_.stack();
        for (auto it = stack.rbegin(); it != stack.rend(); ++it) {
            if (*it != name) others.push_back(*it);
        }
        for (const std::string& other : others) {
            const play::FrontEndWindow::Touched o = window(other).touched(x, y, promptAction, reach);
            if (!o.action.empty()) {
                t = o;
                break;
            }
        }
    }
    if (t.row < 0 && t.action.empty() && t.button.empty() && t.arrow == 0) {
        // (On a phone the log is the only way to see what was missed; a tap
        // where nothing is drawn, as on a movie, is no miss.)
        std::string near;
        for (const std::string& n : navigator_.stack()) near += window(n).texturesNear(y, reach);
        if (!navigator_.overlay().empty()) near += window(navigator_.overlay()).texturesNear(y, reach);
        if (!near.empty()) {
            core::logInfo("touch: nothing at " + std::to_string(int(x)) + "," + std::to_string(int(y)) + " on " + name +
                          "; textures at that height:" + near);
        }
        return keys;
    }
    const play::FrontEndWindow::PointerOutcome o = w.tap(t);
    if (o.moved) touchMoved_ = true;
    if (o.hold != 0) {
        // A slider's - or + moves it for a moment (it moves while held: 10%).
        touchHold_ = {};
        (o.hold < 0 ? touchHold_.left : touchHold_.right) = true;
        touchHoldSeconds_ = 0.2f;
    }
    if (o.selectLater) {
        later_ = o;
        laterWindow_ = name;
        laterStepped_ = laterDrawn_ = false;
    }
    return o.keys;
}

void FrontEnd::hover(float x, float y, float reach) {
    if (navigator_.frozen() || navigator_.message() || navigator_.pending()) return;
    const std::string name = navigator_.top();
    if (name.empty()) return;
    play::FrontEndWindow& w = window(name);
    if (w.transitions().running()) return;
    const auto none = [](const std::string&) { return std::string(); };
    if (kindOf(name) == "cheats") {
        extras_.pointCheats(w, x, y, reach, false, sounds_);
        return;
    }
    const play::FrontEndWindow::Touched t = w.touched(x, y, none, reach);
    if (controls_ && kindOf(name) == "optionscontrols") {
        if (!t.button.empty()) controls_->point(w, t.button, false, sounds_);
        return;
    }
    if (w.hover(t)) touchMoved_ = true;
}

bool FrontEnd::pressHold(float x, float y, float reach) {
    releaseHold();
    if (navigator_.frozen() || navigator_.message() || navigator_.pending()) return false;
    const std::string name = navigator_.top();
    if (name.empty()) return false;
    play::FrontEndWindow& w = window(name);
    if (w.transitions().running()) return false;
    const auto none = [](const std::string&) { return std::string(); };
    const play::FrontEndWindow::Touched t = w.touched(x, y, none, reach);
    if (!t.slider || t.arrow == 0) return false;
    if (w.tap(t).moved) touchMoved_ = true;  // (its row or button taken; the hold moves it)
    touchHold_ = {};
    (t.arrow < 0 ? touchHold_.left : touchHold_.right) = true;
    touchHeld_ = true, touchHeldFor_ = 0.0f, touchHeldWindow_ = name;
    return true;
}

void FrontEnd::releaseHold() {
    if (!touchHeld_) return;
    touchHeld_ = false;
    touchHoldSeconds_ = std::max(0.0f, 0.2f - touchHeldFor_);  // (a tap: 0.2 s in all)
}

std::string FrontEnd::kindOf(const std::string& name) const {
    const frontend::Flow::Entry* e = flow_.window(name);
    return e ? core::toLower(e->get("kind")) : std::string();
}

bool FrontEnd::pressBar(float x, float y, float reach, float height) {
    releaseBar();
    if (navigator_.frozen() || navigator_.message() || navigator_.pending()) return false;
    const std::string name = navigator_.top();
    if (name.empty()) return false;
    play::FrontEndWindow& w = window(name);
    if (w.transitions().running()) return false;
    const auto none = [](const std::string&) { return std::string(); };
    const play::FrontEndWindow::Touched t = w.touched(x, y, none, reach);
    if (!w.pressBar(t, x, y)) {
        // A car's view, nothing of the window's own over it: turned by the finger.
        const bool nothing = t.row < 0 && t.button.empty() && t.action.empty() && t.arrow == 0;
        if (!nothing || !play::ShowroomView::turnableAt(x, y)) return false;
        turning_ = true, turnX_ = x, turnY_ = y, turnHeight_ = std::max(height, 1.0f);
    }
    barWindow_ = name;
    return true;
}

void FrontEnd::dragBar(float x, float y) {
    if (barWindow_.empty() || barWindow_ != navigator_.top()) return;
    if (turning_) {
        play::ShowroomView::drag((x - turnX_) / turnHeight_, (y - turnY_) / turnHeight_);
        turnX_ = x, turnY_ = y;
        return;
    }
    if (window(barWindow_).dragBar(x, y)) sounds_.play("SELECT");  // (a tick a block)
}

void FrontEnd::releaseBar() {
    if (const auto it = windows_.find(core::toLower(barWindow_)); it != windows_.end() && it->second)
        it->second->releaseBar();
    barWindow_.clear();
    turning_ = false;
}

void FrontEnd::stepInfo(const std::string& name, const std::string& kind, frontend::UiCode code, float seconds) {
    play::FrontEndWindow& w = window(name);
    const auto go = [&](const char* action) {
        if (auto route = flow_.route(name, action)) follow(*route);
    };
    if (kind == "careercrew") {
        if (info_.stepCrew(w, code, sounds_)) go("back");
    } else if (kind == "careerrespectoverview") {
        bool help = false;
        if (info_.stepOverview(w, code, sounds_, seconds, help)) go("back");
        if (help) go("help");
    } else if (kind == "careerrespecthelp") {
        if (code == frontend::UiCode::Back) {
            sounds_.play("CLICK");
            go("back");
        }
    } else if (kind == "careerstatsmenu") {
        const int r = info_.stepStatsMenu(w, code, sounds_);
        if (r == -2) go("back");
        if (r == 0) go("graph");
        if (r == 1) go("cars");
        if (r == 2) go("map");
    } else if (kind == "careerstats") {
        if (info_.stepGraph(w, code, sounds_)) go("back");
    } else if (kind == "careercitymap") {
        if (info_.stepMap(w, code, sounds_)) {
            audio_.stopSpeech();
            audio_.setMusicShare(1.0f);
            go("back");
        }
    } else {
        switch (info_.stepCars(w, code, sounds_)) {
            case CareerInfoScreens::CarsChoice::Back:
                go("back");
                break;
            case CareerInfoScreens::CarsChoice::ModCar:
                carselCar_ = info_.modCar();
                carselFromStats_ = true;
                go("modcar");
                break;
            case CareerInfoScreens::CarsChoice::None:
                break;
        }
    }
}

void FrontEnd::stepPhone(const std::string& name, const std::string& kind, frontend::UiCode code, float seconds) {
    using N = frontend::Navigator::Move;
    if (kind == "careerphone") {
        switch (phone_.stepPhone(window(name), code, sounds_, seconds)) {
            case CareerPhoneScreens::Choice::Close:
                if (career_.career()) game::career::advice::phoneClosed(*career_.career());
                navigator_.request(N::Close);
                break;
            case CareerPhoneScreens::Choice::Answers:
                navigator_.request(N::Open, "cmsmobilephonemenu");
                break;
            default:
                break;
        }
    } else if (kind == "careerphonecontacts") {
        switch (phone_.stepContacts(window(name), window("cmsmobilephone"), code, sounds_)) {
            case CareerPhoneScreens::ContactChoice::Dialled:
            case CareerPhoneScreens::ContactChoice::Back:
                navigator_.request(N::Close);
                break;
            case CareerPhoneScreens::ContactChoice::ChangePhone:
                navigator_.request(N::Open, "cmsmobilechoose");
                break;
            case CareerPhoneScreens::ContactChoice::None:
                break;
        }
    } else if (kind == "careerphonemenu") {
        if (phone_.stepAnswers(window(name), window("cmsmobilephone"), code, sounds_)) navigator_.request(N::Close);
    } else {
        switch (phone_.stepChoose(window(name), code, sounds_)) {
            case CareerPhoneScreens::ChooseChoice::Close:
                navigator_.request(N::Close);
                break;
            case CareerPhoneScreens::ChooseChoice::AskBuy:
                showMessage("career_phone_buy");
                break;
            case CareerPhoneScreens::ChooseChoice::NoCash:
                showMessage("career_phone_nocash");
                break;
            case CareerPhoneScreens::ChooseChoice::None:
                break;
        }
    }
}

bool FrontEnd::stepAdvice(const std::string& name, const std::string& kind) {
    // docs/formats/career.md, "Advice".
    using N = frontend::Navigator::Move;
    game::career::Career* career = career_.career();
    if (!career || navigator_.message() || navigator_.pending()) return false;
    game::career::AdviceSession& a = career->advice;
    if (a.toPhone) {
        // The phone, which calls the advised crew by itself.
        a.toPhone = false;
        phone_.use(career);
        phone_.openByPlayer();
        navigator_.request(N::Open, "cmsmobilephone");
        return true;
    }
    if (kind == "careerhub") {
        if (a.toDealer) {
            a.toDealer = false;
            career->markMoney();
            if (auto route = flow_.route(name, "Dealership")) follow(*route);
            return true;
        }
        if (a.toCalendar || a.toHost) {
            a.toCalendar = false;  // the host's flag is the calendar's to take
            if (auto route = flow_.route(name, "GoRace")) follow(*route);
            return true;
        }
    } else if (a.toHost) {
        // HOST YOUR OWN EVENTS: the setup, for the first free day.
        a.toHost = false;
        a.shown = false;
        host_.begin(*career, career->nextFreeDay());
        if (auto route = flow_.route(name, "host")) follow(*route);
        return true;
    }
    if (game::career::advice::opensByItself(*career)) {
        navigator_.request(N::Open, "cmsadvice");
        return true;
    }
    return false;
}

void FrontEnd::stepScreen(const std::string& name, frontend::UiCode code, bool anyPressed, bool anyHeld,
                          float seconds) {
    const frontend::Flow::Entry* e = flow_.window(name);
    if (!e) return;
    Screen& s = screens_[core::toLower(name)];
    s.time += seconds;
    const std::string kind = core::toLower(e->get("kind"));
    // (testing) A career window opened by itself (--first) with no career:
    // shown, but it takes no input.
    if (name == first_ && !career_.career() && kind.rfind("career", 0) == 0) return;
    const std::string next = e->get("next");
    const auto go = [&](const std::string& to) {
        if (!to.empty()) navigator_.request(frontend::Navigator::Move::SwitchTo, to);
    };
    // The phone rings on the hub and the calendar.
    if ((kind == "careerhub" || kind == "careercalendar" || kind == "careercrew" || kind == "careerrespectoverview") &&
        !navigator_.message() && !navigator_.pending()) {
        phone_.use(career_.career());
        if (phone_.deliver(seconds, name)) {
            navigator_.request(frontend::Navigator::Move::Open, "cmsmobilephone");
            return;
        }
    }
    if (kind == "careercrew" || kind == "careerrespectoverview" || kind == "careerrespecthelp" ||
        kind == "careerstatsmenu" || kind == "careerstats" || kind == "careerstatscars" || kind == "careercitymap") {
        stepInfo(name, kind, code, seconds);
        return;
    }
    if ((kind == "careerhub" || kind == "careercalendar") && stepAdvice(name, kind)) return;
    if (kind == "careerphone" || kind == "careerphonecontacts" || kind == "careerphonemenu" ||
        (kind == "choosephone" && careerPhoneOpen())) {
        stepPhone(name, kind, code, seconds);
        return;
    }
    if (kind == "careerflyby") {
        const CareerFlyby::Step step = flyby_.step(window(name), code, seconds, audio_.speechPlaying());
        if (step == CareerFlyby::Step::Narrate) audio_.playSpeech(e->get("narration"));
        if (step == CareerFlyby::Step::Done || step == CareerFlyby::Step::Skipped) {
            if (step == CareerFlyby::Step::Skipped) sounds_.play("CLICK");
            audio_.stopSpeech();
            audio_.setMusicShare(1.0f);
            if (auto route = flow_.route(name, "done")) follow(*route);
        }
        return;
    }
    if (kind == "pass") {
        go(next);
    } else if (kind == "timed") {
        if (s.time >= e->number("time", 0.0f)) go(next);
    } else if (kind == "movie") {
        // Its end, or a key: any key held ("key"), or a fresh press
        // ("fresh"), after `skip_delay` seconds.
        const std::string skip = core::toLower(e->get("skip"));
        if (s.skipAt < 0.0f && ((skip == "key" && anyHeld) || (skip == "fresh" && anyPressed))) s.skipAt = s.time;
        const bool skipped = s.skipAt >= 0.0f && s.time - s.skipAt >= e->number("skip_delay", 0.0f);
        // Its end: the movie played to its end, or (no movie support) its length.
        // (Its own movie: the one before it may still be on the player.)
        const std::string own = window(name).movie();
        const bool playing = !own.empty() && core::toLower(movies_.name()) == core::toLower(own);
        const bool ended = playing ? movies_.finished() : !video::available() && s.time >= s.movieLength;
        if (skipped || ended) go(next);
    } else if (kind == "pressstart") {
        if (anyPressed) {
            sounds_.play("CLICK");
            go(next);
        }
    } else if (kind == "arcadekinds" || kind == "arcadeseries" || kind == "arcaderaces") {
        play::FrontEndWindow& w = window(name);
        const ArcadeScreens::Choice c = kind == "arcadekinds"    ? series_->stepKinds(w, code)
                                        : kind == "arcadeseries" ? series_->stepSeries(w, code)
                                                                 : series_->stepRaces(w, code);
        if (c == ArcadeScreens::Choice::Locked) sounds_.play("NO");
        if (c != ArcadeScreens::Choice::Back && c != ArcadeScreens::Choice::Enter) return;
        sounds_.play("CLICK");
        // A Show Off race: VIEW SHOWOFF TUTORIAL? once per visit of the
        // series list; either way the race then loads.
        const assets::ArcadeRace* race = series_->chosenRace();
        if (kind == "arcaderaces" && c == ArcadeScreens::Choice::Enter && race &&
            core::toLower(race->type) == "showoff" && !arcadeTutorialAsked_) {
            arcadeTutorialAsked_ = true;
            if (auto route = flow_.route(name, "select")) tutorialReturn_ = route->target;
            showMessage("showoff_tutorial");
            return;
        }
        if (auto route = flow_.route(name, c == ArcadeScreens::Choice::Back ? "back" : "select")) follow(*route);
    } else if (kind == "customgroups" || kind == "customcar" || kind == "customtype" || kind == "customsetup") {
        play::FrontEndWindow& w = window(name);
        const CustomScreens::Choice c = kind == "customgroups" ? custom_.stepGroups(w, code, sounds_)
                                        : kind == "customcar"  ? custom_.stepCar(w, code, sounds_)
                                        : kind == "customtype" ? custom_.stepType(w, code, sounds_)
                                                               : custom_.stepSetup(w, code, sounds_);
        // The LAN game's set-up: a client follows the host, the host's choices go out.
        if (kind == "customgroups") lan_.stepGroups(w);
        if (kind == "customtype" && careerSession()) stepCareerType(w, c);
        if (kind == "customsetup") lan_.stepSetup(w);
        if (kind == "customsetup" && c == CustomScreens::Choice::Go) lan_.setupDone();
        followCustom(name, c);
    } else if (kind == "linksearch") {
        followLan(name, lan_.stepSearch(window(name), code, sounds_, chosenProfile_, seconds));
    } else if ((kind == "linklobby" || kind == "linkselcar" || kind == "onlinecareerdrivers" ||
                kind == "onlinecareercars" || kind == "onlinecareergrid") &&
               lan_.online() && (code == frontend::UiCode::Select4 || code == frontend::UiCode::Select5)) {
        // Online: PLAYERS (SELECT4) and FRIENDS (SELECT5) over the session,
        // this machine's players un-readied first (as the original).
        sounds_.play("CLICK");
        if (net::lan::LanSession* session = lan_.session()) {
            for (const net::lan::SessionPlayer& p : session->players()) {
                if (p.mine()) session->setReady(p.index, false);
            }
        }
        // (Back from the career's set-up: the GRID once reached, else the
        // set-up from its start.)
        online_.socialFrom(OnlineCareerSetUp::isSetUpWindow(name) ? careerSetUp_.entryWindow() : name);
        navigator_.request(frontend::Navigator::Move::SwitchTo,
                           code == frontend::UiCode::Select4 ? "online_players" : "online_friends");
    } else if (kind == "onlinecareerdrivers") {
        if (careerSetUp_.stepDrivers(window(name), code, sounds_))
            navigator_.request(frontend::Navigator::Move::SwitchTo, OnlineCareerSetUp::kCars);
    } else if (kind == "onlinecareercars") {
        switch (careerSetUp_.stepCars(window(name), code, sounds_)) {
            case OnlineCareerSetUp::CarsAsk::Repair:
                showMessage("online_career_repair");
                break;
            case OnlineCareerSetUp::CarsAsk::NoCash:
                showMessage("online_career_repair_nocash");
                break;
            case OnlineCareerSetUp::CarsAsk::Go:
                navigator_.request(frontend::Navigator::Move::SwitchTo, OnlineCareerSetUp::kLoad);
                break;
            case OnlineCareerSetUp::CarsAsk::None:
                break;
        }
    } else if (kind == "onlinecareergrid") {
        switch (careerSetUp_.stepGrid(window(name), code, sounds_)) {
            case OnlineCareerSetUp::GridAsk::PinkSlipGarageFull:
                showMessage("online_pinkslip_full");
                break;
            case OnlineCareerSetUp::GridAsk::PinkSlipTwoPlayers:
                showMessage("online_pinkslip_two");
                break;
            case OnlineCareerSetUp::GridAsk::PinkSlipWarning:
                showMessage("online_pinkslip_warning");
                break;
            case OnlineCareerSetUp::GridAsk::None:
                break;
        }
    } else if (kind == "linklobby") {
        // An online career game's host goes on to the race type.
        LanScreens::Ask ask = lan_.stepLobby(window(name), code, sounds_);
        if (careerSession() && ask.route == "select") ask.route = "career_select";
        followLan(name, ask);
    } else if (kind == "linkselcar") {
        followLan(name, lan_.stepCarChoice(window(name), code, sounds_));
    } else if (kind == "onlinelogon") {
        followOnline(name, online_.stepLogon(window(name), code, sounds_));
    } else if (kind == "onlineaccount") {
        followOnline(name, online_.stepForm(window(name), code, sounds_));
    } else if (kind == "onlinemain") {
        followOnline(name, online_.stepMain(window(name), code, sounds_));
    } else if (kind == "onlinemode") {
        followOnline(name, online_.stepMode(window(name), code, sounds_));
    } else if (kind == "onlinearcaderesults") {
        followOnline(name, online_.stepResults(window(name), code, sounds_, seconds));
    } else if (kind == "onlinefriends") {
        followOnline(name, online_.stepSocial(window(name), name, code, sounds_, seconds));
    } else if (kind == "onlinestats") {
        followOnline(name, online_.stepScoreboard(window(name), code, sounds_, seconds));
    } else if (kind == "onlinearcadesearch") {
        followOnline(name, online_.stepSearch(window(name), code, sounds_, chosenProfile_));
    } else if (kind == "onlinecareercreate") {
        followOnline(name, online_.stepCareerCreate(window(name), code, sounds_, chosenProfile_));
    } else if (kind == "onlinecareersearch") {
        followOnline(name, online_.stepCareerSearch(window(name), code, sounds_, chosenProfile_));
    } else if (kind == "onlinearcadecreate") {
        followOnline(name, online_.stepArcadeCreate(window(name), code, sounds_, chosenProfile_));
    } else if (kind == "splitcar") {
        stepSplitCar(window(name));  // each player's own input (the step's code is the menus')
    } else if (kind == "tutorial") {
        stepTutorial(window(name), code);
    } else if (kind == "saving" && autosaveNotice_) {
        // The arcade's notice: up as long as the game's save took (measured).
        if (s.time >= e->number("notice", 0.0f)) {
            autosaveNotice_ = false;
            // (The way on closes it with the rest, or it closes alone.)
            if (afterNotice_)
                follow(*std::exchange(afterNotice_, std::nullopt));
            else
                navigator_.request(frontend::Navigator::Move::Close, {});
        }
    } else if (kind == "saving") {
        // The write once the window has been up `hold` seconds (the port's
        // choice: the game's own save job is not decoded), then away.
        if (savePending_ && s.time >= e->number("hold", 0.0f)) {
            savePending_ = false;
            bool saved = saveArcadeProgress();
            if (careerSavePending_) {
                careerSavePending_ = false;
                saved = career_.save() && saved;
            }
            const bool leave = saved && careerLeaving_;
            careerLeaving_ = false;
            if (leave) {
                // Saved on the way out of the career: the main menu (in place
                // of the SAVING... window and the hub under it).
                if (auto route = flow_.route("cmsmainmenu", "left")) follow(*route);
                return;
            }
            navigator_.request(frontend::Navigator::Move::Close, {});
            if (!saved) showMessage("save_failed");
        }
    } else if (kind == "profiles") {
        stepProfiles(window(name), code);
    } else if (kind == "keyboard" || kind == "chooselogo" || kind == "choosephone") {
        stepCreate(name, kind, code);
    } else if (kind == "hiscores" || kind == "credits" || kind == "cheats") {
        play::FrontEndWindow& w = window(name);
        const ExtrasScreens::Choice c = kind == "hiscores"  ? extras_.stepHiScores(w, code)
                                        : kind == "credits" ? extras_.stepCredits(w, code, sounds_)
                                                            : extras_.stepCheats(w, code, sounds_);
        if (c == ExtrasScreens::Choice::Applied) {
            applyCheat(extras_.cheatEffect());
            showMessage("cheat_applied");
            return;
        }
        if (c == ExtrasScreens::Choice::Invalid) {
            showMessage("cheat_invalid");
            return;
        }
        if (c == ExtrasScreens::Choice::Back) {
            sounds_.play("CLICK");
            if (auto route = flow_.route(name, "back")) follow(*route);
        }
    } else if (kind == "arcadeloading" || kind == "customloading") {
        // On the way back from a race: the game shows it for three frames,
        // then loads the front end (the port has nothing to load) and goes on
        // once it has come in: the menu music and the race list (or the
        // arcade results when the race brought news). Otherwise, once it has
        // been on screen the app loads the race.
        if (afterRace_) {
            if (s.time < 3.0f / 60.0f || window(name).transitions().running()) return;
            afterRace_ = false;
            audio_.startMusic();
            // The LAN game: its lobby, the game list when the session was lost,
            // the main menu (the network closed) after a network error.
            const bool network = custom_.shared() && lan_.leftLost();
            const char* word = afterRaceNews_                          ? "news"
                               : network                               ? "network"
                               : custom_.shared() && !lan_.inSession() ? "lost"
                                                                       : "done";
            if (careerSetUp_.staked() && !lan_.inSession()) settleStakeOnLeave();
            const auto route = customRoute(name, word);
            if (network) lan_.close();
            if (route) follow(*route);
            return;
        }
        if (s.time > 0.1f && kind == "customloading" && custom_.shared()) {
            // The LAN game's race, from the session (gone: back to the list).
            lanRace_ = lan_.buildRace();
            raceWanted_ = lanRace_;
            // A pink slip's stake: the car saved away as the race starts
            // (once: the loading screen may build the race again).
            if (lanRace_ && careerSession() && careerSetUp_.pinkSlip() && !careerSetUp_.staked()) {
                careerSetUp_.stake([this] { career_.save(); });
                pinkWatch_ = {};
                pinkWatch_.hosting = lan_.hosting();
            }
            if (!lanRace_) {
                if (auto route = customRoute(name, "lost")) follow(*route);
            }
            return;
        }
        if (s.time > 0.1f) {
            raceWanted_ = true;
            customRace_ = kind == "customloading";
            const assets::ArcadeRace* scripted = scriptedRace_ ? arcade_.races().find(scriptedRace_) : nullptr;
            if (!customRace_ && scripted) {
                wantedSpec_ = game::raceSpec(*scripted);
            } else if (!customRace_ && series_->chosenRace()) {
                wantedSpec_ = game::raceSpec(*series_->chosenRace());
            }
        }
    } else if (kind == "arcaderesults") {
        if (code != frontend::UiCode::Select && code != frontend::UiCode::Back) return;
        sounds_.play("CLICK");
        // A series just completed goes back to the series list.
        if (auto route = flow_.route(name, series_->news().seriesComplete ? "complete" : "ok")) follow(*route);
    } else if (kind == "optionssongs") {
        // SOUNDTRACKS: ticks kept as they change; DONE or BACK back to AUDIO.
        if (!songs_) return;
        const auto r = songs_->step(window(name), code, lastMoved_, sounds_, seconds);
        if (r == play::SoundtrackScreen::Result::None) return;
        if (saveOptions_) saveOptions_();
        if (auto route = flow_.route(name, r == play::SoundtrackScreen::Result::Done ? "done" : "back")) follow(*route);
    } else if (kind == "mods") {
        // MODS: DONE keeps the changes (and reads the game again when
        // other mods would load), BACK drops them.
        if (!mods_) return;
        const auto r = mods_->step(window(name), code, lastMoved_, sounds_);
        if (r == play::ModsScreen::Result::None) return;
        if (r == play::ModsScreen::Result::Done) {
            if (!mods_->save()) {
                showMessage("mods_write_failed");
                return;
            }
            if (mods_->changed()) modsChanged_ = true;
        }
        if (auto route = flow_.route(name, r == play::ModsScreen::Result::Done ? "done" : "back")) follow(*route);
    } else if (kind == "optionscontrols") {
        // The port's controls page: DONE keeps the bindings, BACK leaves them.
        if (!controls_) return;
        const play::ControlsScreen::Result r = controls_->step(window(name), code, sounds_, seconds);
        if (r == play::ControlsScreen::Result::None) return;
        if (r == play::ControlsScreen::Result::Done && saveOptions_) saveOptions_();  // the preset
        if (auto route = flow_.route(name, r == play::ControlsScreen::Result::Done ? "done" : "back")) follow(*route);
    } else if (kind.rfind("options", 0) == 0 && kind != "optionsmenu") {
        // An options page: left by DONE or BACK, the options kept.
        const play::OptionsScreens::Result r =
            optionsScreens_.stepPage(kind, window(name), code, held_, seconds, sounds_);
        if (r == play::OptionsScreens::Result::None) return;
        if (r == play::OptionsScreens::Result::Songs) {
            if (auto route = flow_.route(name, "songs")) follow(*route);
            return;
        }
        // DISPLAY: the new display at once, and the question whether to keep
        // it (saved only on YES).
        if (kind == "optionsdisplay" && r == play::OptionsScreens::Result::Done &&
            optionsScreens_.takeDisplayChanged()) {
            applyDisplay(options_);
            if (auto route = flow_.route(name, "done")) follow(*route);
            displayAsked_ = 0;
            showMessage("display_keep");
            return;
        }
        if (saveOptions_) saveOptions_();
        if (r == play::OptionsScreens::Result::Done && !options_.language.empty() &&
            options_.language != assets::language().id) {
            changeLanguage(name);
            return;
        }
        if (auto route = flow_.route(name, r == play::OptionsScreens::Result::Done ? "done" : "back")) follow(*route);
    } else if (kind == "careercalendar") {
        CareerCalendar* calendar = career_.calendar();
        if (!calendar) return;
        using C = CareerCalendar::Choice;
        switch (calendar->step(window(name), code, sounds_)) {
            case C::Back:
                sounds_.play("CLICK");
                if (auto route = flow_.route(name, "back")) follow(*route);
                break;
            case C::Key:
                if (auto route = flow_.route(name, "key")) follow(*route);
                break;
            case C::SpecialAhead:
                showMessage("career_special_ahead");
                break;
            case C::AskGo:
                sounds_.play("CLICK");
                showMessage("career_go_to_event");
                break;
            case C::Host:
                // A day to host on: the meet's setup.
                sounds_.play("CLICK");
                if (career_.career() && career_.calendar()) {
                    host_.begin(*career_.career(), career_.calendar()->hostDate());
                    if (auto route = flow_.route(name, "host")) follow(*route);
                }
                break;
            case C::None:
                break;
        }
    } else if (kind == "careercars") {
        using C = CareerEventScreens::Choice;
        switch (events_.stepCars(window(name), code, sounds_)) {
            case C::Back:
                sounds_.play("CLICK");
                showMessage(events_.leaveCostsRespect() ? "career_leave_special" : "career_leave_event");
                break;
            case C::Repair:
                showMessage("career_repair");
                break;
            case C::NoCash:
                showMessage("career_repair_nocash");
                break;
            case C::NoGo:
                sounds_.play("NO");
                break;
            case C::Spec:
                if (career_.career()) {
                    const auto& garage = career_.career()->state().garage;
                    const int car = events_.specCar();
                    if (car >= 0 && car < int(garage.size()))
                        carSpec_.show(*career_.career(), garage[size_t(car)], true);
                }
                if (auto route = flow_.route(name, "spec")) follow(*route);
                break;
            case C::Go:
                sounds_.play("CLICK");
                events_.meeting()->buildGrid();
                if (events_.meeting()->grid().size() <= 1) {
                    startCareerRace(name);
                } else if (auto route = flow_.route(name, "grid")) {
                    follow(*route);
                }
                break;
            case C::None:
                break;
        }
    } else if (kind == "careerdrivers") {
        switch (events_.stepDrivers(window(name), code, sounds_)) {
            case CareerEventScreens::DriversChoice::Back:
                sounds_.play("CLICK");
                showMessage(events_.leaveCostsRespect() ? "career_leave_special" : "career_leave_event");
                break;
            case CareerEventScreens::DriversChoice::Done:
                if (auto route = flow_.route(name, "cars")) follow(*route);
                break;
            case CareerEventScreens::DriversChoice::None:
                break;
        }
    } else if (kind == "careerslip") {
        switch (gridWalk_.stepSlip(window(name), code, held_, seconds, sounds_)) {
            case CareerGridWalk::SlipChoice::Ask:
                showMessage("career_slip_ask");
                break;
            case CareerGridWalk::SlipChoice::Back:
                if (auto route = flow_.route(name, "back")) follow(*route);
                gridWalk_.slipClosed(window("cmsgridwalk"));
                break;
            case CareerGridWalk::SlipChoice::None:
                break;
        }
    } else if (kind == "careergridwalk") {
        using C = CareerGridWalk::Choice;
        switch (gridWalk_.step(window(name), code, sounds_)) {
            case C::Leave:
                showMessage(events_.betweenRaces() && !events_.meeting()->watching() ? "career_championship_leave"
                            : gridWalk_.leaveLine() > 0                              ? "career_grid_leave"
                            : events_.leaveCostsRespect()                            ? "career_leave_special"
                                                                                     : "career_leave_event");
                break;
            case C::Bet:
            case C::Challenge:
                if (auto route = flow_.route(name, "bet")) follow(*route);
                break;
            case C::Watch:
                if (auto route = flow_.route(name, "slip")) follow(*route);
                break;
            case C::Race:
                gridWalk_.close();
                startCareerRace(name);
                break;
            case C::None:
                break;
        }
    } else if (kind == "careerbet") {
        using C = CareerBetScene::Choice;
        switch (betScene_.step(window(name), movies_, code, sounds_, seconds)) {
            case C::Ask:
                showMessage("career_bet_ask");
                break;
            case C::Popup: {
                // The respect popup over the scene (the change is made).
                const int crew = betScene_.popupCrew(), amount = betScene_.popupAmount();
                const int now = career_.career() ? career_.career()->state().crews[size_t(crew)].respect : 0;
                careerAfter_.setPopup(crew, std::max(0, now - amount), amount, betScene_.note());
                if (auto route = flow_.route(name, "popup")) follow(*route);
                break;
            }
            case C::Contact:
                showMessage("career_bet_note");
                break;
            case C::CarStats:
                // CHECK CAR: the rival's car's spec on top (another car's
                // view: its logos at once).
                if (career_.career()) carSpec_.show(*career_.career(), betScene_.rivalCar(), false);
                if (auto route = flow_.route(name, "car")) follow(*route);
                break;
            case C::Save:
                // The game's autosave: a pink slip's car is out of the
                // garage while it is written.
                if (!career_.save()) showMessage("save_failed");
                betScene_.saved();
                break;
            case C::End: {
                using E = game::career::BetTalk::End;
                const E end = betScene_.end();
                betScene_.close();
                window(name).setMovie("MOVIE", "", false);  // (not played again while the window goes)
                movies_.stop();
                audio_.setMusicShare(1.0f);
                audio_.setMovieVolume(options_.sfx);
                if (end == E::Race) {
                    gridWalk_.close();
                    startCareerRace(name);
                } else if (auto route = flow_.route(name, end == E::Grid          ? "grid"
                                                          : end == E::EventClosed ? "closed"
                                                                                  : "quit")) {
                    follow(*route);
                }
                break;
            }
            case C::None:
                break;
        }
    } else if (kind == "careerloading") {
        // On the way back from the race: three frames, then the hub; else,
        // once on screen, the app runs the race.
        if (afterRace_) {
            if (s.time < 3.0f / 60.0f || window(name).transitions().running()) return;
            afterRace_ = false;
            careerRace_ = false;
            audio_.startMusic();
            // After a test drive: the garage on the same car, BACK reading
            // CAREER MENU; the money unmarked, so leaving it saves.
            if (testDrive_) {
                testDrive_.reset();
                careerFromRace_ = true;
                if (career_.career()) career_.career()->unmarkMoney();
                if (auto route = flow_.route(name, "garage")) follow(*route);
                return;
            }
            // A championship with races to come: a side bet's leader, then the grid.
            const char* word = events_.judged()           ? "done"
                               : events_.sideBetDecided() ? "bet"
                               : events_.betweenRaces()   ? "grid"
                                                          : "left";
            if (auto route = flow_.route(name, word)) follow(*route);
            stakeNote_ = events_.takeStakeNote();
            if (!stakeNote_.empty()) showMessage("career_stake_note");
            return;
        }
        if (s.time > 0.1f && testDrive_) {
            raceWanted_ = true;
        } else if (s.time > 0.1f && events_.race()) {
            raceWanted_ = true;
            careerRace_ = true;
        }
    } else if (kind == "careerresults") {
        events_.stepResults(window(name), seconds, sounds_);
        // VIEW WINNING CAR: its spec on top (another car's view).
        game::career::CarRecord winner;
        if (code == frontend::UiCode::Select2 && career_.career() && events_.winningCar(winner)) {
            carSpec_.show(*career_.career(), winner, false);
            if (auto route = flow_.route(name, "car")) follow(*route);
            return;
        }
        if (code != frontend::UiCode::Select) return;
        sounds_.play("CLICK");
        // CONTINUE: the event closed, the respect applied; the career saved
        // (the game's autosave), then the hub.
        events_.closeResults();
        // A side bet or pink slip: the leader after the race first.
        if (events_.meeting() && events_.meeting()->sideBet().agreed) {
            if (auto route = flow_.route(name, "bet")) follow(*route);
            return;
        }
        careerNext(name);
    } else if (kind == "careerbetafter") {
        const bool done = betScene_.stepAftermath(window(name), movies_, code, sounds_);
        if (const int bill = betScene_.takeRepairBill(); bill > 0) {
            repairBill_ = bill;
            showMessage("career_intro_bill");
        }
        if (!done) return;
        // The intro's end: the dealership (the port: not built yet; the
        // intro ends there, the lent car goes back).
        if (career_.career() && career_.career()->state().player.introPending) {
            audio_.setMusicShare(1.0f);
            audio_.setMovieVolume(options_.sfx);
            if (auto route = flow_.route(name, "dealer")) follow(*route);
            return;
        }
        audio_.setMusicShare(1.0f);
        audio_.setMovieVolume(options_.sfx);
        if (events_.betweenRaces()) {  // a championship goes on
            if (auto route = flow_.route(name, "grid")) follow(*route);
            return;
        }
        careerNext(name);
    } else if (kind == "careerdealer" || kind == "careerworkshop") {
        switch (dealer_.stepList(window(name), code, sounds_)) {
            case CareerDealer::Choice::Back:
                // To the hub, saved when the money changed.
                if (auto route = flow_.route(name, "back")) follow(*route);
                if (career_.career() && career_.career()->moneyChangedSinceMark() && !career_.save())
                    showMessage("save_failed");
                break;
            case CareerDealer::Choice::Buy:
                if (auto route = flow_.route(name, "buy")) follow(*route);
                break;
            case CareerDealer::Choice::Open:
                carselCar_ = dealer_.chosenCar();
                carselFromStats_ = false;
                if (auto route = flow_.route(name, "open")) follow(*route);
                break;
            case CareerDealer::Choice::Spec:
                if (career_.career()) {
                    const auto& garage = career_.career()->state().garage;
                    const int car = dealer_.chosenCar();
                    if (car >= 0 && car < int(garage.size()))
                        carSpec_.show(*career_.career(), garage[size_t(car)], true);
                }
                if (auto route = flow_.route(name, "spec")) follow(*route);
                break;
            case CareerDealer::Choice::AskRepair:
                showMessage("career_workshop_repair");
                break;
            case CareerDealer::Choice::NoCash:
                showMessage("career_buy_nocash");
                break;
            case CareerDealer::Choice::None:
                break;
        }
    } else if (kind == "careercarbuy") {
        switch (dealer_.stepBuy(window(name), code, sounds_)) {
            case CareerDealer::BuyChoice::Back:
                dealer_.closeBuy();
                if (auto route = flow_.route(name, "back")) follow(*route);
                break;
            case CareerDealer::BuyChoice::AskBuy:
                showMessage("career_buy_ask");
                break;
            case CareerDealer::BuyChoice::NoCash:
                showMessage("career_buy_nocash");
                break;
            case CareerDealer::BuyChoice::GarageFull:
                showMessage("career_buy_full");
                break;
            case CareerDealer::BuyChoice::Leave:
                // Bought: to the hub, saved.
                dealer_.closeBuy();
                if (auto route = flow_.route(name, "leave")) follow(*route);
                if (career_.career()) career_.career()->moneyChangedSinceMark();
                if (!career_.save()) showMessage("save_failed");
                break;
            case CareerDealer::BuyChoice::None:
                break;
        }
    } else if (kind == "careercarmenu") {
        using C = CareerCarMenu::Choice;
        switch (carMenu_.step(window(name), code, sounds_)) {
            case C::Leave:
                // To the car collection (or the stats' one it came from),
                // saved when the money changed.
                if (auto route = flow_.route(name, carselFromStats_ ? "stats" : careerFromRace_ ? "hub" : "back"))
                    follow(*route);
                if (career_.career() && career_.career()->moneyChangedSinceMark() && !career_.save())
                    showMessage("save_failed");
                break;
            case C::Spec:
                if (career_.career() && carMenu_.car() >= 0)
                    carSpec_.show(*career_.career(), career_.career()->state().garage[size_t(carMenu_.car())], true);
                carMenu_.hideMenu(window(name));
                if (auto route = flow_.route(name, "spec")) follow(*route);
                break;
            case C::NotYet:
                showMessage("not_yet");
                break;
            case C::AskRepair:
                showMessage("career_carmenu_repair");
                break;
            case C::NoCash:
                showMessage("career_buy_nocash");
                break;
            case C::AskSell:
                showMessage("career_carmenu_sell");
                break;
            case C::Shop:
                carMenu_.hideMenu(window(name));
                if (auto route = flow_.route(name, "shop")) follow(*route);
                break;
            case C::Dyno:
                if (auto route = flow_.route(name, "dyno")) follow(*route);
                break;
            case C::TestDrive:
                // Alone on the Speedway, after the garage's cut scene.
                if (career_.career()) {
                    testDrive_ = std::make_unique<game::career::CareerRace>(
                        game::career::testDriveRace(*career_.career(), carMenu_.car()));
                    testDriveCar_ = carMenu_.car();
                    if (auto route = flow_.route(name, "testdrive")) follow(*route);
                }
                break;
            case C::Scheme:
                if (career_.career()) {
                    // The crew's scheme as the profile keeps it (none: all 0).
                    carMenu_.hideMenu(window(name));
                    preview_.use(*career_.career(), carMenu_.car(), carMenu_.view());
                    const auto bytes = career_.crewScheme();
                    scheme_.use(*career_.career(), carMenu_.car(), &preview_,
                                bytes ? CareerSchemeScreen::fromBytes(*bytes) : CareerSchemeScreen::Scheme{});
                    if (auto route = flow_.route(name, "scheme")) follow(*route);
                }
                break;
            case C::Customise:
                carMenu_.hideMenu(window(name));
                if (career_.career()) parts_.use(*career_.career(), carMenu_.car());
                if (auto route = flow_.route(name, "customise")) follow(*route);
                break;
            case C::None:
                break;
        }
    } else if (kind == "careerhostsetup" || kind == "careerhostrace" || kind == "careerhostsummary") {
        using C = CareerHostScreens::Choice;
        const C choice = kind == "careerhostsetup"  ? host_.stepSetup(window(name), code, sounds_)
                         : kind == "careerhostrace" ? host_.stepRace(window(name), code, sounds_)
                                                    : host_.stepSummary(window(name), code, sounds_);
        switch (choice) {
            case C::Next:
                if (auto route = flow_.route(name, "next")) follow(*route);
                break;
            case C::Refused:
                showMessage("career_host_refused");
                break;
            case C::Cancel:
                showMessage("career_host_cancel");
                break;
            case C::AskCreate:
                showMessage("career_host_create");
                break;
            case C::None:
                break;
        }
    } else if (kind == "careertestdrivescene") {
        using R = CareerTestDriveScene::Result;
        switch (testDriveScene_.step(code, sounds_, seconds)) {
            case R::Drive:
                if (auto route = flow_.route(name, "go")) follow(*route);
                break;
            case R::Back:
                testDrive_.reset();
                if (auto route = flow_.route(name, "back")) follow(*route);
                break;
            case R::None:
                break;
        }
    } else if (kind == "careerdyno") {
        if (dyno_.step(window(name), code, sounds_, seconds)) {
            audio_.setMusicShare(1.0f);
            if (auto route = flow_.route(name, "back")) follow(*route);
        }
    } else if (kind == "careerscheme") {
        using C = CareerSchemeScreen::Choice;
        switch (scheme_.step(window(name), code, sounds_)) {
            case C::Back:
                if (auto route = flow_.route(name, "back")) follow(*route);
                break;
            case C::Ask:
                showMessage("career_scheme_ask");
                break;
            case C::Box:
            case C::Refused:
                showMessage("career_scheme_box");
                break;
            case C::None:
                break;
        }
    } else if (driveKind(kind)) {
        using C = CareerPartsShop::Choice;
        parts_.setInput(held_, seconds);
        const C c = parts_.stepDrive(kind, window(name), window("carsel"), code, sounds_);
        if (!navigator_.overlay().empty()) {
            if (kind == "careerexhaust") parts_.showMeters(window(navigator_.overlay()));
            if (kind == "careergears") parts_.showGearMeters(window(navigator_.overlay()));
        }
        switch (c) {
            case C::Go:
                if (auto route = flow_.route(name, parts_.go())) follow(*route);
                break;
            case C::Ask:
                showMessage("career_part_buy");
                break;
            case C::AskGears:
                showMessage("career_gears_ask");
                break;
            case C::Refused:
                careerBoxLine_ = parts_.boxLine();
                showMessage("career_part_box");
                break;
            default:
                break;
        }
    } else if (paintKind(kind)) {
        using PC = CareerPaintShop::Choice;
        paint_.setInput(held_, seconds);
        const PC c = paint_.step(kind, window(name), window("carsel"), code, sounds_);
        switch (c) {
            case PC::Back:
            case PC::Go:
                paint_.close(window("carsel"));
                if (auto r = flow_.route(name, c == PC::Back ? std::string("back") : paint_.go())) follow(*r);
                break;
            case PC::Ask:
                if (paint_.question() == CareerPaintShop::Question::RimColour && !paint_.canBuyRimColour()) {
                    sounds_.play("NO");
                    careerBoxLine_ = 1884;
                    showMessage("career_part_box");
                } else {
                    showMessage("career_paint_ask");
                }
                break;
            case PC::Box:
            case PC::Refused:
                careerBoxLine_ = paint_.boxLine();
                showMessage("career_part_box");
                break;
            case PC::None:
                break;
        }
    } else if (stylingKind(kind)) {
        using SC = CareerStylingShop::Choice;
        styling_.setInput(held_, seconds);
        const SC c = styling_.step(kind, window(name), window("carsel"), code, sounds_);
        const auto leave = [&](const std::string& route) {
            styling_.close(kind, window("carsel"));
            // Built afresh each time (Open: kept, its REMOVE / CHANGE row
            // drew nothing on a second visit after the colours' row).
            if (kind == "careerneon") stale_.insert(name);
            if (auto r = flow_.route(name, route)) follow(*r);
        };
        switch (c) {
            case SC::Back:
                leave("back");
                break;
            case SC::Go:
                if (styling_.go() == "colour") paint_.stickerColour();
                if (styling_.go() == "exhaust") parts_.setSupplier(styling_.supplier());
                leave(styling_.go());
                break;
            case SC::Done:
                leave("done");
                break;
            case SC::Ask:
                if (styling_.canBuy()) {
                    showMessage("career_style_buy");
                } else {
                    sounds_.play("NO");
                    careerBoxLine_ = 1884;  // INSUFFICIENT CASH
                    showMessage("career_part_box");
                }
                break;
            case SC::Box:
                careerBoxLine_ = styling_.boxLine();
                showMessage("career_part_box");
                break;
            case SC::None:
                break;
        }
    } else if (kind == "careerpartcategories" || kind == "careerpartlevels" || kind == "careerpartmakers") {
        using C = CareerPartsShop::Choice;
        play::FrontEndWindow& w = window(name);
        const C c = kind == "careerpartcategories" ? parts_.stepCategories(w, code, sounds_)
                    : kind == "careerpartlevels"   ? parts_.stepLevels(w, code, sounds_)
                                                   : parts_.stepMakers(w, window("carsel"), code, sounds_);
        if (kind == "careerpartmakers" && !navigator_.overlay().empty())
            parts_.showMeters(window(navigator_.overlay()));
        switch (c) {
            case C::Back:
                if (kind == "careerpartmakers") parts_.closeMakers(window("carsel"));
                if (auto route = flow_.route(name, "back")) follow(*route);
                break;
            case C::Next:
                if (auto route = flow_.route(name, "next")) follow(*route);
                break;
            case C::Go:
                if (parts_.go() == "suppliers") styling_.makersOf(int(assets::PartCategory::Exhaust), parts_.level());
                if (auto route = flow_.route(name, parts_.go())) follow(*route);
                break;
            case C::AskGears:
                showMessage("career_gearbox_buy");  // a J1CustomCars gearbox variant
                break;
            case C::Spec:
                if (career_.career() && carMenu_.car() >= 0)
                    carSpec_.show(*career_.career(), career_.career()->state().garage[size_t(carMenu_.car())], true);
                if (auto route = flow_.route(name, "spec")) follow(*route);
                break;
            case C::Ask:
                showMessage(kind == "careerpartlevels" ? "career_part_remove" : "career_part_buy");
                break;
            case C::Refused:
            case C::Hint:
                careerBoxLine_ = parts_.boxLine();
                showMessage("career_part_box");
                break;
            case C::None:
                break;
        }
    } else if (kind == "careertuningshop") {
        using C = CareerTuningShop::Choice;
        switch (shop_.step(window(name), code, sounds_, seconds)) {
            case C::Close:
                navigator_.request(frontend::Navigator::Move::Close);
                break;
            case C::NoPacks:
                navigator_.request(frontend::Navigator::Move::Close);
                showMessage("career_shop_none");
                break;
            case C::AskBuy:
                showMessage("career_shop_buy");
                break;
            case C::NoCash:
                showMessage("career_buy_nocash");
                break;
            case C::None:
                break;
        }
    } else if (kind == "careercarspec") {
        using C = CareerCarSpec::Choice;
        switch (carSpec_.step(code, sounds_)) {
            case C::Close:
                navigator_.request(frontend::Navigator::Move::Close);
                break;
            case C::ShowLogos:
                navigator_.request(frontend::Navigator::Move::Overlay, "car_statslogos");
                break;
            case C::HideLogos:
                navigator_.request(frontend::Navigator::Move::CloseOverlay);
                break;
            case C::None:
                break;
        }
    } else if (kind == "careersummary") {
        if (careerAfter_.stepSummary(window(name), code, sounds_)) careerNext(name);
    } else if (kind == "careerrespect") {
        if (!careerAfter_.stepRespect(window(name), code, sounds_)) return;
        if (career_.career()) career_.career()->respectNotes().clear();
        audio_.setMusicShare(1.0f);
        careerNext(name);
    } else if (kind == "careerrespectmsg") {
        if (careerAfter_.stepPopup(window(name), code, sounds_))
            navigator_.request(frontend::Navigator::Move::Close, "");
    } else if (kind == "careeradvice") {
        if (adviceScreen_.step(window(name), code, sounds_)) navigator_.request(frontend::Navigator::Move::Close, {});
    } else if (kind == "careerkey") {
        // The calendar key closes on SELECT only.
        if (code != frontend::UiCode::Select) return;
        sounds_.play("CLICK");
        navigator_.request(frontend::Navigator::Move::Close, {});
    } else if (kind == "menu" || kind == "optionsmenu" || kind == "careerhub" || kind == "careermeeting" ||
               kind == "multimenu") {
        if (kind == "multimenu") greySplit(window(name));  // a pad plugged in or out
        if (code != frontend::UiCode::Select && code != frontend::UiCode::Back) return;
        std::string action = "back";
        if (code == frontend::UiCode::Select) {
            const frontend::Menu* menu = window(name).menus().find(e->get("menu", "MENU"));
            const frontend::MenuItem* item = menu ? menu->selectedItem() : nullptr;
            if (!item || !item->enabled) return;
            action = item->action;
        }
        // One player's custom race, or split screen's two (a Joy-Con pair
        // split first: the system's controller screen).
        if (action == "custom" || action == "split") custom_.setShared(false);
        if (action == "custom") custom_.setPlayers(1);
        if (kind == "multimenu" && action == "split") {
            if (devices_ && devices_->controllersSplittable && arrange_ && !arrange_(2)) {
                sounds_.play("NO");
                return;
            }
            custom_.setPlayers(2);
        }
        if (kind == "multimenu" && action == "back" && rejoin_) rejoin_();
        // (BACK out of the options into the autosave makes no sound, as the game.)
        if (!(kind == "optionsmenu" && action == "back" && saveProgress_)) sounds_.play("CLICK");
        // The hub's DEALERSHIP and WORKSHOP mark the money: leaving them
        // saves only when it changed.
        if (kind == "careerhub" && (action == "Dealership" || action == "Workshop") && career_.career())
            career_.career()->markMoney();
        // ADVICE: one is chosen each time.
        if (kind == "careerhub" && action == "Advice" && career_.career())
            game::career::advice::choose(*career_.career());
        // MOBILE PHONE: the player opens it.
        if (kind == "careerhub" && action == "Phone") {
            phone_.use(career_.career());
            phone_.openByPlayer();
        }
        // The meeting: ENTER asks for the fee first; BACK asks before
        // leaving (docs/formats/career.md, "At the event").
        if (kind == "careermeeting") {
            if (action == "enter" && events_.meeting()) {
                if (events_.meeting()->asksFee()) {
                    showMessage("career_enter_fee");
                } else if (auto route = flow_.route(name, events_.enter() ? "drivers" : "cars")) {
                    follow(*route);
                }
                return;
            }
            if (action == "back") {
                showMessage(events_.leaveCostsRespect() ? "career_leave_special" : "career_leave_event");
                return;
            }
            // WATCH: a spectator; the grid of the rival crews, the grid walk.
            if (action == "watch" && events_.meeting()) {
                events_.meeting()->watch();
                events_.meeting()->buildGrid();
                if (auto route = flow_.route(name, "watch")) follow(*route);
                return;
            }
        }
        // CAREER: the profile's career read; CONTINUE / NEW GAME for one past
        // its intro, else a new career begins (docs/formats/career.md).
        // ONLINE: the login first, unless the player is logged in.
        if (core::toLower(action) == "online") action = online_.loggedIn() ? "online_main" : "online_logon";
        if (core::toLower(action) == "cmshub") {
            const CareerScreens::Entry entry = career_.enter();
            action = entry == CareerScreens::Entry::Continue  ? "career_continue"
                     : entry == CareerScreens::Entry::Started ? "career_new"
                                                              : "career_failed";
            // A new career: the intro, T.K.'s challenge first.
            if (entry == CareerScreens::Entry::Started && career_.career()) events_.beginIntro(*career_.career());
        }
        // A row of the mods' arcade series: its list, in the windows they share.
        if (action.rfind(kModArcadeRow, 0) == 0) {
            modArcade_ = modArcades_[size_t(std::atoi(action.c_str() + kModArcadeRow.size()))].get();
            action = "modarcade";
        }
        if (auto route = flow_.route(name, action)) {
            // The tutorial videos go back to the window they were opened from.
            if (route->target == "vid_tutorial") tutorialReturn_ = name;
            // Leaving the options (DONE or BACK) with a profile in use: the
            // game's autosave, AUTOSAVING... on top, then on.
            if (kind == "optionsmenu" && (action == "done" || action == "back") && saveProgress_) {
                afterNotice_ = *route;
                autosaveNotice_ = true;
                navigator_.request(frontend::Navigator::Move::Open, "autosave");
                return;
            }
            follow(*route);
        }
    }
}

void FrontEnd::scriptCommand(const std::string& command) {
    const std::string top = navigator_.top();
    const frontend::Flow::Entry* e = top.empty() ? nullptr : flow_.window(top);
    if (command == "event" && e && core::toLower(e->get("kind")) == "careercalendar" && career_.calendar())
        career_.calendar()->focusNextEvent(window(top));
    if (command == "pinkslip" && e && core::toLower(e->get("kind")) == "careercalendar" && career_.calendar())
        career_.calendar()->focusNextEvent(window(top), CareerCalendar::EventKind::PinkSlip);
    if (command == "teamrace" && e && core::toLower(e->get("kind")) == "careercalendar" && career_.calendar())
        career_.calendar()->focusNextEvent(window(top), CareerCalendar::EventKind::Team);
    if (command == "start" && e && core::toLower(e->get("kind")) == "careergridwalk") gridWalk_.focusStart(window(top));
    if (command.rfind("arcade:", 0) == 0 && e && core::toLower(e->get("kind")) == "arcaderaces") {
        const int number = std::atoi(command.c_str() + 7);
        if (!arcade_.races().find(number)) return;
        scriptedRace_ = number;
        if (auto route = flow_.route(top, "select")) follow(*route);
    }
    if (command.rfind("challenge:", 0) == 0 && e && series_ != &arcade_ &&
        core::toLower(e->get("kind")) == "arcaderaces") {
        const std::string challenge = command.substr(10);
        const auto has = std::find_if(modArcades_.begin(), modArcades_.end(),
                                      [&](const auto& list) { return list->choose(challenge); });
        if (has != modArcades_.end()) {
            series_ = modArcade_ = has->get();
        } else if (series_ != &challenges_ || !challenges_.choose(challenge)) {
            return;
        }
        if (auto route = flow_.route(top, "select")) follow(*route);
    }
}

void FrontEnd::careerNext(const std::string& from) {
    // docs/formats/career.md, "After the results".
    game::career::Career* c = career_.career();
    if (c && !c->awards().empty()) {
        if (auto route = flow_.route(from, "summary")) follow(*route);
        return;
    }
    if (c && !c->respectNotes().empty()) {
        if (auto route = flow_.route(from, "respect")) follow(*route);
        return;
    }
    // The new respect kept; then, Open: the game's SAVING... window here (the
    // port saves at once).
    if (c) c->commitRespect();
    careerFromRace_ = true;
    if (!career_.save()) showMessage("save_failed");
    // Then: the intro's dealership; the hub after a lost pink slip or a race
    // watched; else the garage on the car raced (the player's grid car, else
    // the crew's first, else the first). The money is marked either way.
    const game::career::Meeting* m = events_.meeting();
    std::string route = "continue";
    if (c && c->state().player.introPending) {
        route = "dealer";
    } else if (c && !c->pinkSlipLost && m && !m->watching()) {
        int car = -1, crewCar = -1;
        for (const game::career::Meeting::GridEntry& g : m->grid()) {
            if (g.crew != 0) continue;
            if (crewCar < 0) crewCar = g.car;
            if (g.member == 0 && car < 0) car = g.car;
        }
        carselCar_ = car >= 0 ? car : crewCar >= 0 ? crewCar : 0;
        carselFromStats_ = false;
        if (carselCar_ < int(c->state().garage.size())) route = "garage";
    }
    if (c && route != "continue") c->markMoney();
    if (auto r = flow_.route(from, route)) follow(*r);
}

void FrontEnd::openCareerLoading(play::FrontEndWindow& w) {
    // The career's loading screen (the game's `loader`): the tip by the race
    // (game::LoadingTips), a team race's reminder among them.
    const game::career::CareerRace* race = testDrive_ ? testDrive_.get() : events_.race();
    game::LoadingTips::Race r;
    r.career = true;
    if (race) {
        r.type = race->spec.type;
        r.teamRace = race->teamRace;
    }
    const size_t tip = loadingTips_.pick(r);
    if (tip < strings_.size()) w.screen().setText("TIP_MSG", strings_[tip]);
    w.screen().setMultiline("TIP_MSG", true);
}

void FrontEnd::startCareerRace(const std::string& from) {
    // The race from the grid; the loading screen runs it.
    events_.buildRace();
    if (auto route = flow_.route(from, "go")) follow(*route);
}

void FrontEnd::testDriveEnded(float tyreWear, float brakeWear, float nitroTank) {
    game::career::Career* c = career_.career();
    if (!c || testDriveCar_ < 0 || size_t(testDriveCar_) >= c->state().garage.size()) return;
    game::career::keepRaceWear(c->state().garage[size_t(testDriveCar_)], tyreWear, brakeWear, nitroTank);
    c->garageChanged();
}

void FrontEnd::raceEnded(const std::vector<game::ArcadeProgress::Result>& results) {
    // The race is judged, then the loading screen opens again with its own
    // art and a new tip, as the game's way back to the front end
    // (docs/formats/game-modes.md, "Series and progress").
    raceWanted_ = false;
    // A custom championship's next race: the loading screen again, which runs it
    // (a career one's is started from the grid).
    const bool nextCustom = std::exchange(nextCustomRace_, false);
    if (!lanRace_ && !testDrive_ && !careerRace_ && nextCustom) {
        opened(navigator_.top());
        return;
    }
    // The LAN game's race: nothing judged; the lobby (or the list) next.
    if (lanRace_) {
        lanRace_ = false;
        afterRace_ = true;
        afterRaceNews_ = false;
        opened(navigator_.top());
        return;
    }
    if (careerRace_ || testDrive_) {
        afterRace_ = true;
        opened(navigator_.top());
        return;
    }
    // A custom race unlocks nothing (the arcade's rules judge only its own);
    // nor does a race a test script picked.
    const bool judged = !customRace_ && !scriptedRace_;
    scriptedRace_ = 0;
    afterRaceNews_ = judged && series_->finishRace(results).any();
    if (judged && series_ != &arcade_) {
        const char* section = series_ == &challenges_ ? kChallengeSection : kArcadeSeriesSection;
        if (series_->won()) {
            const std::vector<std::string> won = series_->challengesWon();
            if (series_ != &challenges_) {
                for (const auto& list : modArcades_) list->setOtherWins(won);
            }
            if (saveSeries_) saveSeries_(section, won);
        }
    } else if (judged) {
        saveArcadeProgress();
    }
    // (The game autosaves a win's progress as the lists come back.)
    if (judged && series_->won() && saveProgress_) arcadeAutosave_ = true;
    afterRace_ = true;
    opened(navigator_.top());
}

void FrontEnd::draw(gfx::Device& device, float width, float height, float seconds, float frameSeconds) {
    movies_.advance(frameSeconds);
    if (!laterWindow_.empty() && laterStepped_) laterDrawn_ = true;
    // The race list's car and map move with every frame drawn, not by the
    // game's steps: on a screen faster than 60 Hz they would judder.
    const std::string top = navigator_.top();
    const frontend::Flow::Entry* e = top.empty() ? nullptr : flow_.window(top);
    const std::string topKind = e ? core::toLower(e->get("kind")) : std::string();
    if (topKind == "arcaderaces" || topKind == "arcadekinds" || topKind == "arcadeseries" ||
        topKind == "arcadeloading" || topKind == "arcaderesults")
        series_->stepRaceViews(window(top), frameSeconds);
    if (topKind == "careercalendar" && career_.calendar()) career_.calendar()->animate(window(top), frameSeconds);
    if (topKind == "careercars") events_.stepViews(window(top), frameSeconds);
    if (topKind == "onlinecareercars" || topKind == "onlinecareergrid")
        careerSetUp_.stepViews(window(top), frameSeconds);
    if (topKind == "careerdealer" || topKind == "careerworkshop") dealer_.animateList(window(top), frameSeconds);
    if (topKind == "careercarbuy") dealer_.animateBuy(frameSeconds);
    // A car's menu keeps its garage view moving under the shops over it.
    if (std::find(navigator_.stack().begin(), navigator_.stack().end(), "carsel") != navigator_.stack().end())
        carMenu_.animate(frameSeconds);
    preview_.step(frameSeconds);
    if (topKind == "careerflyby") flyby_.animate(frameSeconds);
    if (topKind == "careercitymap") {
        info_.animateMap(frameSeconds);
        const std::string line = info_.takeNarration();
        if (line == "stop")
            audio_.stopSpeech();
        else if (!line.empty())
            audio_.playSpeech(line);
    }
    if (topKind == "careerhostsetup" || topKind == "careerhostrace" || topKind == "careerhostsummary")
        host_.animate(frameSeconds);
    if (topKind == "careercarspec") carSpec_.animate(window(top), frameSeconds);
    if (topKind == "careerdyno") dyno_.animate(frameSeconds);
    if (topKind == "careermeeting") events_.stepMap(frameSeconds);
    if (topKind == "careergridwalk") gridWalk_.animate(window(top), frameSeconds);
    if (topKind == "careerbet" || topKind == "careerbetafter") betScene_.animate(window(top), frameSeconds);
    if (topKind == "customcar" || topKind == "customsetup") custom_.stepViews(window(top), frameSeconds);
    if (topKind == "linkselcar") lan_.stepViews(window(top), frameSeconds);
    if (topKind == "splitcar") custom_.stepSplitViews(window(top), frameSeconds);
    const bool boxOpen = messageBox_ != nullptr;
    static core::Section& windows = core::section("menu draw: windows");
    const core::SectionTimer timer(windows);
    for (const std::string& name : navigator_.stack()) {
        play::FrontEndWindow& w = window(name);
        w.screen().setFramesOnly(boxOpen);
        w.draw(device, movies_, width, height, seconds, frameSeconds);
    }
    if (!navigator_.overlay().empty()) {
        window(navigator_.overlay()).draw(device, movies_, width, height, seconds, frameSeconds);
    }
    if (messageBox_) messageBox_->draw(device, movies_, width, height, seconds, frameSeconds);
    // The black fade over every window (the test drive's cut scene's shots).
    if (topKind == "careertestdrivescene") fade_.draw(testDriveScene_.fade());
}

} // namespace engstrom

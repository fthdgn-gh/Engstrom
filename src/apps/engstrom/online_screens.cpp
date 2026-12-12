#include "online_screens.h"

#include "assets/frontend/high_scores.h"
#include "assets/frontend/languages.h"
#include "core/log.h"
#include "core/text.h"
#include "net/online/gamespy.h"
#include "net/udp_socket.h"

#include <algorithm>
#include <chrono>

namespace engstrom {

namespace {

// english.txt lines.
constexpr size_t kOnline = 1493;
constexpr size_t kChooseNick = 683, kEnterNick = 684, kEnterEmail = 685, kChoosePassword = 686, kVerifyPassword = 687,
                 kEnterPassword = 688;
constexpr int kBadNick = 1538, kBadEmail = 1539, kBadPassword = 1540, kPasswordsDiffer = 1541;
constexpr size_t kPublic = 691, kPrivate = 692, kFirstGroup = 716, kAllCars = 723, kAllCarsLine = 1910,
                 kFirstMods = 1907, kYes = 105, kAny = 668;
constexpr size_t kWaiting = 667, kRacing = 666;
constexpr size_t kSearching = 679, kSelectGame = 677, kNoGames = 1548;
// QUICK JOIN joins this long after the first valid game came.
constexpr float kQuickWaits = 3.0f;

constexpr int kAnyValue = 9999;
constexpr size_t kMostMet = 20;  // the players met, kept for PLAYERS (Engstrom's count)
// (Engstrom's) the master's challenge awaited this long before CREATING
// GAME... gives up (the original waits without end).
constexpr float kListingGivesUp = 30.0f;

bool validEmail(const std::string& e) {
    const size_t at = e.find('@');
    return !e.empty() && at != std::string::npos && at != 0 && e.back() != '@';
}

std::string stars(const std::string& s) {
    return std::string(s.size(), '*');
}

} // namespace

OnlineScreens::OnlineScreens(const std::vector<std::string>& strings, const std::vector<std::string>& jetText,
                             LanScreens& lan)
    : strings_(strings), jetText_(jetText), lan_(lan), careerPages_(strings) {}

OnlineScreens::~OnlineScreens() = default;

std::string OnlineScreens::line(size_t n) const {
    return n < strings_.size() ? strings_[n] : std::string();
}

std::string OnlineScreens::jetLine(size_t n) const {
    return n < jetText_.size() ? jetText_[n] : std::string();
}

void OnlineScreens::signOut() {
    play_.reset();
    lan_.close();
    if (account_) account_->logout();
    friends_.reset();
    account_.reset();
    stats_.reset();
    statusSent_ = "-";
    login_.reset();
    nick_.clear();
}

OnlineScreens::Ask OnlineScreens::update(float seconds) {
    Ask ask;
    if (login_) {
        login_->update(seconds);
        if (login_->result() == net::online::Login::Result::LoggedIn) {
            account_ = login_->takeAccount();
            login_.reset();
            nick_ = edit_.nick;
            // The stats while logged in.
            if (!network_) network_ = std::make_unique<net::online::SystemNetwork>(everyServerAt_);
            const net::online::Game game;
            stats_ = std::make_unique<net::online::OnlineStats>(
                *network_, game, net::online::Servers::forDomain(game, domain_),
                net::online::OnlineStats::Player{account_->profileId(), edit_.nick, edit_.password},
                uint32_t(std::chrono::duration_cast<std::chrono::milliseconds>(
                             std::chrono::steady_clock::now().time_since_epoch())
                             .count()));
            friends_ = std::make_unique<net::online::FriendList>(*account_);
            statusSent_ = "Online";  // (the login sent it)
            core::logInfo("online: logged in as " + nick_);
            ask.closeMessage = true;
            ask.window = "online_main";
        } else if (login_->result() == net::online::Login::Result::Failed) {
            messageLine_ = login_->failedLine();
            login_.reset();
            ask.closeMessage = true;
            ask.message = "online_error";
        }
    }
    if (account_) {
        account_->update(seconds);
        if (account_->state() == net::online::AccountConnection::State::Failed) {
            // The account's connection lost: signed out (the original's
            // error callback logs off too).
            core::logWarning("online: the account's connection was lost");
            signOut();
        }
    }
    if (stats_) stats_->update(seconds);
    if (friends_) friends_->update();
    if (account_) keepStatus(seconds);
    if (friendJoin_) {
        const Ask j = stepFriendJoin();
        if (!j.window.empty() || !j.message.empty() || !j.route.empty() || j.closeMessage) return j;
    }
    if (play_) {
        play_->update(seconds);
        keepListing();
        if (quick_) {
            const Ask q = stepQuick(seconds);
            if (!q.window.empty() || !q.message.empty() || !q.route.empty()) return q;
        }
        if (creating_) {
            creatingFor_ += seconds;
            if (play_->listed()) {
                creating_ = false;
                ask.closeMessage = true;
                ask.window = "link_lobby";
            } else if (play_->failed() || creatingFor_ > kListingGivesUp) {
                // "Connection to network lost. Please try again."
                creating_ = false;
                play_->stopHosting();
                if (auto* s = lan_.session()) s->leave();
                messageLine_ = -110;
                ask.closeMessage = true;
                ask.message = "online_network_lost";
            }
        }
    }
    return ask;
}

// --- LOGON ---------------------------------------------------------------------------

void OnlineScreens::openLogon(play::FrontEndWindow& w) {
    // The EULA's elements: never shown on PC.
    for (const char* id : {"EULA_OPTIONTEXT", "EULA_VIEWICON", "EULA_WARNING", "EULA_MENU"})
        w.screen().setVisible(id, false);
}

OnlineScreens::Ask OnlineScreens::stepLogon(play::FrontEndWindow& w, frontend::UiCode code,
                                            frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    if (code == C::Back) {
        sounds.play("CLICK");
        return {"back", "", false, "", false};
    }
    if (code != C::Select) return {};
    const frontend::Menu* menu = w.menus().find("MENU");
    const frontend::MenuItem* item = menu ? menu->selectedItem() : nullptr;
    if (!item) return {};
    sounds.play("CLICK");
    if (item->action == "server") {
        editing_ = {Field::Kind::Domain, 0, domain_, 63};
        keyboardReturn_ = "online_logon_gs";
        return {"", "", false, "", true};
    }
    if (domain_.empty()) return {"", "online_no_server", false, "", false};
    if (item->action == "connect") {
        edit_ = store_.load ? store_.load() : assets::OnlineAccount{};
        create_ = false;
        return {"connect", "", false, "", false};
    }
    if (item->action == "create") {
        edit_ = {};
        verify_.clear();
        create_ = true;
        return {"create", "", false, "", false};
    }
    return {};
}

// --- the account forms ------------------------------------------------------------------

void OnlineScreens::openForm(play::FrontEndWindow& w, bool create) {
    create_ = create;
    focus_ = std::make_unique<frontend::ButtonFocus>(w.screen().window());
    if (!focusAfterKeyboard_.empty()) focus_->focus(focusAfterKeyboard_);
    showForm(w);
}

void OnlineScreens::showForm(play::FrontEndWindow& w) const {
    w.screen().setText("NICK", edit_.nick);
    w.screen().setText("EMAIL", edit_.email);
    w.screen().setText("PASSWORD", stars(edit_.password));
    if (create_) w.screen().setText("VERIFY", stars(verify_));
    if (!focus_) return;
    for (const std::string& id : focus_->buttons()) w.screen().setHighlighted(id, focus_->focused(id));
}

OnlineScreens::Ask OnlineScreens::stepForm(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    if (!focus_ || login_) return {};
    if (code == C::Back) {
        sounds.play("CLICK");
        return {"back", "", false, "", false};
    }
    if (code == C::Up || code == C::Down || code == C::Left || code == C::Right) {
        if (focus_->step(code)) sounds.play("SELECT");
        showForm(w);
        return {};
    }
    if (code != C::Select) return {};
    const std::string id = core::toUpper(focus_->focused());
    sounds.play("CLICK");
    keyboardReturn_ = create_ ? "online_create_gs" : "online_connect_gs";
    const auto ask = [&](Field::Kind kind, size_t title, const std::string& text, size_t most, const char* next) {
        editing_ = {kind, title, text, most};
        focusAfterKeyboard_ = next;
        return Ask{"", "", false, "", true};
    };
    if (id == "NICKTITLE" || id == "B_NICK")
        return ask(Field::Kind::Nick, create_ ? kChooseNick : kEnterNick, edit_.nick, 30,
                   create_ ? "B_EMAIL" : "EMAILTITLE");
    if (id == "EMAILTITLE" || id == "B_EMAIL")
        return ask(Field::Kind::Email, kEnterEmail, edit_.email, 50, create_ ? "B_PASSWORD" : "PASSTITLE");
    if (id == "PASSTITLE" || id == "B_PASSWORD")
        return ask(Field::Kind::Password, create_ ? kChoosePassword : kEnterPassword, edit_.password, 30,
                   create_ ? "B_VERIFY" : "B_SUBMIT");
    if (id == "B_VERIFY") {
        editing_ = {Field::Kind::Password, kVerifyPassword, verify_, 30};
        focusAfterKeyboard_ = "B_SUBMIT";
        return {"", "", false, "", true};
    }
    if (id != "B_SUBMIT") return {};
    // SUBMIT's checks, in the original's order.
    const auto refuse = [&](int l) {
        messageLine_ = l;
        return Ask{"", "online_error", false, "", false};
    };
    if (edit_.nick.empty()) return refuse(kBadNick);
    if (!validEmail(edit_.email)) return refuse(kBadEmail);
    if (edit_.password.empty()) return refuse(kBadPassword);
    if (create_ && edit_.password != verify_) return refuse(kPasswordsDiffer);
    // Replacing the profile's account asks first.
    const assets::OnlineAccount stored = store_.load ? store_.load() : assets::OnlineAccount{};
    if (create_) {
        accountChanged_ = true;
        if (!stored.nick.empty()) return {"", "online_replace_account", false, "", false};
    } else {
        accountChanged_ = stored.nick != edit_.nick || stored.email != edit_.email || stored.password != edit_.password;
        if (accountChanged_) return {"", "online_replace_account", false, "", false};
    }
    return replaceAnswered(true);
}

OnlineScreens::Ask OnlineScreens::replaceAnswered(bool yes) {
    if (!yes) return {};
    if (store_.save) store_.save(edit_);
    startLogin();
    return {"", "online_logging_in", false, "", false};
}

void OnlineScreens::startLogin() {
    if (!network_) network_ = std::make_unique<net::online::SystemNetwork>(everyServerAt_);
    const net::online::Game game;
    login_ = std::make_unique<net::online::Login>(*network_, game, net::online::Servers::forDomain(game, domain_),
                                                  net::online::Credentials{edit_.nick, edit_.email, edit_.password},
                                                  create_, [this] { return uint32_t(random_()); });
}

void OnlineScreens::edited(const std::string& text) {
    switch (editing_.kind) {
        case Field::Kind::Nick:
            edit_.nick = text;
            break;
        case Field::Kind::Email:
            edit_.email = text;
            break;
        case Field::Kind::Password:
            (editing_.title == kVerifyPassword ? verify_ : edit_.password) = text;
            break;
        case Field::Kind::Domain:
            domain_ = core::toLower(text);
            if (saveDomain_) saveDomain_(domain_);
            break;
    }
}

// --- ONLINE and MODE SELECT -----------------------------------------------------------

void OnlineScreens::openMain(play::FrontEndWindow& w) {
    w.screen().setVisible("GAMESPY", false);
    w.screen().setText("ONLINE", line(kOnline) + ": " + nick_.substr(0, 20));
    // The game's network and the matchmaking, kept while ONLINE's windows are
    // up.
    lan_.setOnline(true, [this] { play_.reset(); });
    if (!play_ && lan_.startNetwork()) {
        if (!network_) network_ = std::make_unique<net::online::SystemNetwork>(everyServerAt_);
        const net::online::Game game;
        net::online::OnlinePlay::Hooks h;
        h.random = [this] { return uint32_t(random_()); };
        h.localAddressToward = [](uint32_t ip) { return net::localAddressToward(ip); };
        play_ = std::make_unique<net::online::OnlinePlay>(
            *network_, game, net::online::Servers::forDomain(game, domain_), lan_.game()->transport(), std::move(h));
    }
}

OnlineScreens::Ask OnlineScreens::stepMain(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    w.screen().setText("ONLINE", line(kOnline) + ": " + nick_.substr(0, 20));
    if (code == C::Back) {
        // The login stays; the game and the matchmaking go.
        sounds.play("CLICK");
        play_.reset();
        lan_.close();
        return {"back", "", false, "", false};
    }
    if (code != C::Select) return {};
    const frontend::Menu* menu = w.menus().find("MENU");
    const frontend::MenuItem* item = menu ? menu->selectedItem() : nullptr;
    if (!item) return {};
    sounds.play("CLICK");
    if (item->action == "quick" || item->action == "search" || item->action == "create") {
        action_ = item->action == "quick" ? 0 : item->action == "search" ? 1 : 2;
        return {"mode", "", false, "", false};
    }
    if (item->action == "sign_out") return {"", "online_sign_out", false, "", false};
    if (item->action == "rankings") return {"rankings", "", false, "", false};
    if (item->action == "friends") {
        socialReturn_.clear();
        return {"friends", "", false, "", false};
    }
    return {"", "not_yet", false, "", false};
}

OnlineScreens::Ask OnlineScreens::stepMode(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    if (code == C::Back) {
        sounds.play("CLICK");
        return {"back", "", false, "", false};
    }
    if (code != C::Select) return {};
    const frontend::Menu* menu = w.menus().find("MENU");
    const frontend::MenuItem* item = menu ? menu->selectedItem() : nullptr;
    if (!item) return {};
    sounds.play("CLICK");
    if (item->action == "career") {
        // ONLINE CAREER RACE: the profile's career, with cars (660, 665).
        careerPages_.setCareer(careerSource_ ? careerSource_() : nullptr);
        if (const int refused = careerPages_.refused()) {
            messageLine_ = refused;
            return {"", "online_error", false, "", false};
        }
        careerGame_ = true;
        if (action_ == 2) {
            backdropChild_ = "online_career_create";
            return {"create", "", false, "", false};
        }
        return {"career_search", "", false, "", false};
    }
    careerGame_ = false;
    if (action_ == 2) {
        backdropChild_ = "online_arcade_create";
        return {"create", "", false, "", false};
    }
    return {"search", "", false, "", false};
}

// --- the arcade game's CREATE ------------------------------------------------------------

void OnlineScreens::loadArcadeChoices() {
    if (!store_.loadArcade) return;
    const assets::OnlineArcadeChoices c = store_.loadArcade();
    arcade_ = {c.access, c.group, c.mods, c.collision};
    criteria_ = {c.minPlayers, c.status, c.searchGroup, c.searchMods, c.searchCollision};
}

void OnlineScreens::saveArcadeChoices() const {
    if (!store_.saveArcade) return;
    store_.saveArcade({arcade_.access, arcade_.group, arcade_.mods, arcade_.collision, criteria_.minPlayers,
                       criteria_.status, criteria_.group, criteria_.mods, criteria_.collision});
}

void OnlineScreens::openArcadeCreate(play::FrontEndWindow& w) {
    loadArcadeChoices();
    arcadeFocus_ = std::make_unique<frontend::ButtonFocus>(w.screen().window());
    // CARS IN GROUP shows while PERFORMANCE GROUP has the focus.
    carsShown_ = false;
    showCarPanel(w, false);
    showArcade(w);
}

void OnlineScreens::showArcade(play::FrontEndWindow& w) const {
    scene::UiScreen& s = w.screen();
    s.setText("ACCESS", line(arcade_.access ? kPrivate : kPublic));
    if (arcade_.group == kAnyValue) {
        s.setText("LEVEL", line(kAny));
    } else {
        s.setText("LEVEL", line(arcade_.group == 7 ? kAllCars : kFirstGroup + size_t(arcade_.group)));
    }
    s.setText("MODS", line(kFirstMods + size_t(std::clamp(arcade_.mods, 0, 2))));
    s.setText("COLLISION", arcade_.collision ? line(kYes) : line(kYes + 1));
    if (!arcadeFocus_) return;
    for (const std::string& id : arcadeFocus_->buttons()) s.setHighlighted(id, arcadeFocus_->focused(id));
    // On SUBMIT the CHANGE arrows go and SUBMIT shows; on a field the reverse.
    if (arcadeFocus_->focused().empty()) return;
    const bool onSubmit = arcadeFocus_->focused("B_SUBMIT");
    for (const char* id : {"ARROW1", "ARROW2", "CHANGETEXT"}) s.setVisible(id, !onSubmit);
    for (const char* id : {"SEL_BUT", "SEL_TEXT"}) s.setVisible(id, onSubmit);
}

void OnlineScreens::showCarPanel(play::FrontEndWindow& w, bool show) {
    // Every element named with CARMENU (the original shows and hides by name).
    for (const char* id : {"CARMENU", "CARMENU_BG", "CARMENU_TITLE", "CARMENU_LINE"}) w.screen().setVisible(id, show);
}

void OnlineScreens::showGroupCars(play::FrontEndWindow& w, frontend::UiSounds& sounds) {
    const bool show = arcadeFocus_ && arcadeFocus_->focused("B_LEVEL");
    if (show != carsShown_) {
        carsShown_ = show;
        sounds.play("SWOOSH");
        showCarPanel(w, show);
    }
    if (!show) return;
    // The group's cars; ALL CARS one line (1910); any group none.
    std::vector<std::string> captions;
    if (arcade_.group == 7) {
        captions.push_back(line(kAllCarsLine));
    } else if (arcade_.group != kAnyValue) {
        captions = lan_.custom().groupCarNames(arcade_.group);
    }
    std::vector<frontend::MenuItem> items;
    for (const std::string& c : captions) {
        frontend::MenuItem item;
        item.caption = c;
        item.action = "none";
        items.push_back(item);
    }
    w.screen().setMenuItems("CARMENU", captions);
    if (frontend::Menu* list = w.menus().find("CARMENU")) {
        list->setItems(items);
        list->select(int(items.size() / 2));
        list->dropHighlight();
    }
}

net::online::HostedGame OnlineScreens::hostedGame() const {
    net::online::HostedGame g;
    g.name = nick_;
    g.sessionId = hostedSession_;
    g.isPrivate = (careerGame_ ? careerSettings_.access : arcade_.access) != 0;
    g.career = careerGame_;
    const net::lan::LanSession* s = lan_.game() ? &lan_.game()->session() : nullptr;
    g.players = s ? int(s->players().size()) : 1;
    g.openSlots = mostPlayers() - g.players;
    // Racing once the race loads.
    g.playing = s && s->stage() >= net::lan::stage::kLoading;
    for (int id = 0; id < 12; ++id) {
        net::online::HostedGame::Attribute a;
        a.id = id;
        if (id == 0) {
            a.isText = true;
            a.text = nick_;
        }
        if (careerGame_) {
            // docs/formats/online.md, "Career games": keys 55..65.
            const game::career::OnlineCareerGame& c = careerSettings_;
            const int values[12] = {0,       int(g.playing), 1,          0,          0, c.pinkSlip, c.team, c.lower,
                                    c.upper, c.criteriaType, c.criteria, c.collision};
            a.number = values[id];
        } else {
            a.number = id == 1    ? int(g.playing)
                       : id == 3  ? arcade_.mods
                       : id == 4  ? arcade_.group
                       : id == 11 ? arcade_.collision
                                  : 0;
        }
        g.attributes.push_back(a);
    }
    return g;
}

OnlineScreens::Ask OnlineScreens::stepArcadeCreate(play::FrontEndWindow& w, frontend::UiCode code,
                                                   frontend::UiSounds& sounds, const std::string& profileName) {
    using C = frontend::UiCode;
    if (!arcadeFocus_ || creating_) return {};
    if (code == C::Back) {
        sounds.play("CLICK");
        return {"back", "", false, "", false};
    }
    const std::string id = core::toUpper(arcadeFocus_->focused());
    if (code == C::Up || code == C::Down) {
        if (arcadeFocus_->step(code)) sounds.play("SELECT");
        showArcade(w);
        showGroupCars(w, sounds);
        return {};
    }
    if (code == C::Left || code == C::Right) {
        const int step = code == C::Right ? 1 : -1;
        if (id == "B_ACCESS") arcade_.access = 1 - arcade_.access;
        if (id == "B_COLLISION") arcade_.collision = 1 - arcade_.collision;
        if (id == "B_MODS") arcade_.mods = (arcade_.mods + step + 3) % 3;
        if (id == "B_LEVEL") {
            // 0..7, then any (9999), round.
            const int order[9] = {0, 1, 2, 3, 4, 5, 6, 7, kAnyValue};
            int at = 0;
            while (at < 9 && order[at] != arcade_.group) ++at;
            arcade_.group = order[(at + step + 9) % 9];
        }
        if (id != "B_SUBMIT") sounds.play("SELECT");
        showArcade(w);
        showGroupCars(w, sounds);
        return {};
    }
    if (code != C::Select || id != "B_SUBMIT") return {};
    sounds.play("CLICK");
    saveArcadeChoices();
    careerGame_ = false;
    return startHosting(profileName);
}

std::vector<net::lan::LocalPlayer> OnlineScreens::localPlayers(const std::string& profileName, int team) const {
    const std::string name = profileName.empty() ? std::string("PLAYER") : profileName;
    std::vector<net::lan::LocalPlayer> players = {
        net::lan::LocalPlayer{name.substr(0, 16), {}, account_ ? account_->profileId() : 0}};
    // A team race's crew mates: places of their own, named as the
    // original's (":CPU1", ":CPU2").
    for (int i = 1; i < team; ++i) players.push_back({":CPU" + std::to_string(i), {}, 0});
    return players;
}

net::lan::CareerRules OnlineScreens::careerRules() const {
    // An online career game's rules for the session (none for an arcade game).
    net::lan::CareerRules r;
    if (!careerGame_) return r;
    r.on = true;
    r.team = std::clamp(careerSettings_.team, 1, 3);
    r.pinkSlip = careerSettings_.pinkSlip != 0;
    r.lower = careerSettings_.lower;
    r.upper = careerSettings_.upper;
    r.criteriaType = careerSettings_.criteriaType;
    r.criteria = careerSettings_.criteria;
    return r;
}

OnlineScreens::Ask OnlineScreens::startHosting(const std::string& profileName) {
    if (!play_ || !lan_.game()) {
        messageLine_ = -110;
        return {"", "online_network_lost", false, "", false};
    }
    // The LAN game's session, hosted; the game on the master's list.
    net::lan::LanSession& session = lan_.game()->session();
    if (session.inSession()) session.leave();
    session.host(std::u16string(nick_.begin(), nick_.end()),
                 localPlayers(profileName, careerGame_ ? careerSettings_.team : 1), mostPlayers());
    session.setCareer(careerRules());
    // The session's id: random, as the original's.
    hostedSession_ = (uint32_t(random_()) & 0x7fffffffu) | 1u;  // rand() + (rand() << 16): never negative
    joinedSession_ = 0;
    play_->host(hostedGame());
    raceCollision_ = careerGame_ ? careerSettings_.collision : arcade_.collision;
    creating_ = true;
    creatingFor_ = 0;
    return {"", "online_creating", false, "", false};
}

// --- the online career's CREATE and SEARCH ---------------------------------------------

OnlineScreens::Ask OnlineScreens::careerAsk(const OnlineCareerScreens::Ask& a, const std::string& profileName) {
    using K = OnlineCareerScreens::Ask::Kind;
    switch (a.kind) {
        case K::Back:
            return {"back", "", false, "", false};
        case K::Message:
            messageLine_ = a.line;
            return {"", "online_error", false, "", false};
        case K::Host:
            careerGame_ = true;
            careerSettings_ = careerPages_.game();
            return startHosting(profileName);
        case K::Search: {
            if (!play_ || !play_->search()) return {};
            careerGame_ = true;
            profileName_ = profileName;
            const bool quick = action_ == 0;
            play_->search()->searchCareer(careerPages_.criteria(), quick);
            if (!quick) return {"results", "", false, "", false};
            if (auto* s = lan_.session(); s && s->inSession()) s->leave();
            quick_ = true;
            quickWaited_ = 0;
            return {"", "online_joining", false, "", false};
        }
        case K::None:
            break;
    }
    return {};
}

OnlineScreens::Ask OnlineScreens::stepCareerCreate(play::FrontEndWindow& w, frontend::UiCode code,
                                                   frontend::UiSounds& sounds, const std::string& profileName) {
    if (creating_) return {};
    return careerAsk(careerPages_.stepCreate(w, code, sounds), profileName);
}

OnlineScreens::Ask OnlineScreens::stepCareerSearch(play::FrontEndWindow& w, frontend::UiCode code,
                                                   frontend::UiSounds& sounds, const std::string& profileName) {
    if (quick_ || joining_) return {};
    return careerAsk(careerPages_.stepSearch(w, code, sounds), profileName);
}

// --- the hosted game kept current ----------------------------------------------------

void OnlineScreens::keepListing() {
    net::lan::LanSession* s = lan_.session();
    const bool hosting = s && s->hosting() && play_->matchmaking() && play_->matchmaking()->reports();
    if (!hosting) {
        if (play_->matchmaking() && play_->matchmaking()->reports() && !creating_) play_->stopHosting();
        return;
    }
    const net::online::HostedGame g = hostedGame();
    if (g.players != listedPlayers_ || g.playing != listedPlaying_) {
        listedPlayers_ = g.players;
        listedPlaying_ = g.playing;
        play_->changeHosted(g);
    }
}

// --- SEARCH -----------------------------------------------------------------------------

void OnlineScreens::openSearch(play::FrontEndWindow& w) {
    loadArcadeChoices();
    searchFocus_ = std::make_unique<frontend::ButtonFocus>(w.screen().window());
    showSearch(w);
}

void OnlineScreens::showSearch(play::FrontEndWindow& w) const {
    scene::UiScreen& s = w.screen();
    const auto anyOr = [&](int v, const std::string& text) { return v == kAnyValue ? line(kAny) : text; };
    s.setText("MIN_PLAYERS", std::to_string(criteria_.minPlayers));
    s.setText("STATUS", anyOr(criteria_.status, line(criteria_.status == 1 ? kRacing : kWaiting)));
    s.setText("LEVEL",
              anyOr(criteria_.group,
                    line(criteria_.group == 7 ? kAllCars : kFirstGroup + size_t(std::max(0, criteria_.group)))));
    s.setText("MODS", anyOr(criteria_.mods, line(kFirstMods + size_t(std::clamp(criteria_.mods, 0, 2)))));
    s.setText("COLLISION", anyOr(criteria_.collision, criteria_.collision ? line(kYes) : line(kYes + 1)));
    if (!searchFocus_) return;
    for (const std::string& id : searchFocus_->buttons()) s.setHighlighted(id, searchFocus_->focused(id));
    if (searchFocus_->focused().empty()) return;
    const bool onSubmit = searchFocus_->focused("B_SUBMIT");
    for (const char* id : {"ARROW1", "ARROW2", "CHANGETEXT"}) s.setVisible(id, !onSubmit);
    // As CREATE (SEARCH's own rule not read).
    for (const char* id : {"SEL_BUT", "SEL_TEXT"}) s.setVisible(id, onSubmit);
}

OnlineScreens::Ask OnlineScreens::stepSearch(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds,
                                             const std::string& profileName) {
    using C = frontend::UiCode;
    if (!searchFocus_ || quick_ || joining_) return {};
    if (code == C::Back) {
        sounds.play("CLICK");
        return {"back", "", false, "", false};
    }
    const std::string id = core::toUpper(searchFocus_->focused());
    if (code == C::Up || code == C::Down) {
        if (searchFocus_->step(code)) sounds.play("SELECT");
        showSearch(w);
        return {};
    }
    const auto cycle = [](int v, std::initializer_list<int> order, int step) {
        const std::vector<int> o(order);
        size_t at = 0;
        while (at < o.size() && o[at] != v) ++at;
        if (at == o.size()) return o[0];
        return o[(at + o.size() + size_t(step + int(o.size()))) % o.size()];
    };
    if (code == C::Left || code == C::Right) {
        const int step = code == C::Right ? 1 : -1;
        if (id == "B_MIN_PLAYERS") {
            // 1..5, held at the ends without a sound.
            const int v = std::clamp(criteria_.minPlayers + step, 1, 5);
            if (v == criteria_.minPlayers) return {};
            criteria_.minPlayers = v;
        }
        if (id == "B_STATUS") criteria_.status = cycle(criteria_.status, {0, 1, kAnyValue}, step);
        if (id == "B_LEVEL") criteria_.group = cycle(criteria_.group, {0, 1, 2, 3, 4, 5, 6, 7, kAnyValue}, step);
        if (id == "B_MODS") criteria_.mods = cycle(criteria_.mods, {0, 1, 2, kAnyValue}, step);
        if (id == "B_COLLISION") criteria_.collision = cycle(criteria_.collision, {0, 1, kAnyValue}, step);
        if (id != "B_SUBMIT") sounds.play("SELECT");
        showSearch(w);
        return {};
    }
    if (code != C::Select || id != "B_SUBMIT" || !play_ || !play_->search()) return {};
    sounds.play("CLICK");
    saveArcadeChoices();
    profileName_ = profileName;
    const bool quick = action_ == 0;
    play_->search()->searchArcade(criteria_, quick);
    if (!quick) return {"results", "", false, "", false};
    // QUICK JOIN: the session left, JOINING GAME... while the search runs.
    if (auto* s = lan_.session(); s && s->inSession()) s->leave();
    quick_ = true;
    quickWaited_ = 0;
    return {"", "online_joining", false, "", false};
}

OnlineScreens::Ask OnlineScreens::stepQuick(float seconds) {
    net::online::GameSearch* search = play_->search();
    if (!search) return {};
    bool anyValid = false;
    for (const auto& f : search->found()) anyValid = anyValid || f.valid;
    // 3 s after the first valid game, or the search's end.
    quickWaited_ = anyValid ? quickWaited_ + seconds : 0.0f;
    if (quickWaited_ <= kQuickWaits && !search->done()) return {};
    quick_ = false;
    search->cancel();
    const int pick = search->preferred();
    if (pick < 0) return {"", "online_none_found", true, "", false};
    return joinChecked(search->found()[size_t(pick)]);
}

namespace {

// A name's place in a numbered config list (any case); 0 when not there.
int placeIn(const std::vector<std::string>& list, const std::string& name) {
    for (size_t i = 1; i < list.size(); ++i) {
        if (core::toLower(list[i]) == core::toLower(name)) return int(i);
    }
    return 0;
}

} // namespace

void OnlineScreens::sessionEvents(const std::vector<net::lan::SessionEvent>& events, const std::string& raceType) {
    // The online stats of a session's races (docs/formats/online.md, "What
    // is reported").
    net::lan::LanSession* s = lan_.session();
    if (!stats_ || !s || !lan_.online()) return;
    using K = net::lan::SessionEvent::Kind;
    for (const net::lan::SessionEvent& e : events) {
        if (e.kind == K::PlayerKnown) {
            if (const net::lan::SessionPlayer* p = s->player(e.machine, e.index); p && p->profile) {
                stats_->ask(p->profile);
                // The players met (PLAYERS lists them after the session's).
                const bool known = std::any_of(met_.begin(), met_.end(),
                                               [&](const SocialScreens::Player& m) { return m.profile == p->profile; });
                if (!p->mine() && !known) {
                    met_.insert(met_.begin(), {p->profile, p->name});
                    if (met_.size() > kMostMet) met_.pop_back();
                }
            }
        } else if (e.kind == K::StageChanged && s->stage() == net::lan::stage::kRace && !s->watchOnly()) {
            // Loaded with more than one racer: the race is started.
            int racers = 0;
            for (const net::lan::SessionPlayer& p : s->players()) racers += p.values.notRacing == 0 ? 1 : 0;
            if (racers > 1) {
                raceReported_ = true;
                stats_->raceStarted();
            }
        } else if (e.kind == K::RaceEnded && raceReported_) {
            raceReported_ = false;
            const net::lan::RaceOutcome& o = s->raceOutcome();
            // A circuit or a sprint only; the host with nobody finished
            // reports nothing, a client clears its race.
            if (o.places.size() < 2 || (raceType != "Circuit" && raceType != "Sprint")) continue;
            if (!o.anyFinished) {
                if (!s->hosting()) stats_->raceCleared();
                continue;
            }
            std::vector<net::online::RatedRacer> racers;
            int self = -1;
            for (size_t i = 0; i < o.places.size(); ++i) {
                const net::lan::RaceOutcome::Racer& r = o.places[i];
                net::online::RatedRacer rated;
                const net::online::PlayerStats* known = r.profile ? stats_->find(r.profile) : nullptr;
                rated.rating = r.mine ? stats_->own().rating : known ? known->rating : 0;
                rated.gone = r.gone;
                rated.finished = r.finished;
                racers.push_back(rated);
                if (r.mine && self < 0 && r.profile) self = int(i);
            }
            if (self >= 0) stats_->raceFinished(self + 1, self, racers);
        }
    }
}

void OnlineScreens::reportLap(const std::string& world, const std::string& car, int bhp, float bestLap,
                              float topSpeed) {
    if (!stats_) return;
    static const std::vector<std::string> routes = assets::readNumberedList("record-routes.toml");
    static const std::vector<std::string> cars = assets::readNumberedList("car-table.toml");
    stats_->lapTime(placeIn(routes, world), placeIn(cars, car), bhp, bestLap, topSpeed);
}

void OnlineScreens::reportShowOff(const std::string& world, const std::string& car, int score) {
    if (!stats_) return;
    static const std::vector<std::string> routes = assets::readNumberedList("record-routes.toml");
    static const std::vector<std::string> cars = assets::readNumberedList("car-table.toml");
    const int route = placeIn(routes, world);
    if (route <= 0) return;
    // Twelve routes a district, in the districts' order.
    stats_->showOffScore((route - 1) / 12 + 1, score, placeIn(cars, car));
}

bool OnlineScreens::carsCollide() const {
    return !lan_.online() || raceCollision_ != 0;
}

OnlineScreens::Ask OnlineScreens::joinChecked(const net::online::FoundGame& game) {
    if (game.career) {
        // The career's checks first (660, 665, then the game's settings).
        careerPages_.setCareer(careerSource_ ? careerSource_() : nullptr);
        if (const int refused = careerPages_.joinRefused(game)) {
            messageLine_ = refused;
            Ask a;
            a.closeMessage = true;
            a.message = "online_error";
            return a;
        }
    }
    return joinFound(game);
}

OnlineScreens::Ask OnlineScreens::joinFound(const net::online::FoundGame& game) {
    net::lan::LanSession* s = lan_.session();
    if (!s || !play_) return {};
    if (s->inSession()) s->leave();
    // A career game: the player and the team's crew mates (its settings
    // kept for the race).
    careerGame_ = game.career;
    if (careerGame_) careerSettings_ = OnlineCareerScreens::settingsOf(game);
    const std::vector<net::lan::LocalPlayer> players =
        localPlayers(profileName_, careerGame_ ? careerSettings_.team : 1);
    play_->join(game, int(players.size()));
    joinedGame_ = game.server.publicAddress;
    joinedSession_ = game.sessionId;
    hostedSession_ = 0;
    raceCollision_ = game.collision;
    s->joinStarted(players);
    s->setCareer(careerRules());
    lan_.setJoining();
    return {"", "online_joining", true, "", false};
}

// --- FRIENDS and PLAYERS -----------------------------------------------------------------

SocialScreens::Context OnlineScreens::socialContext() {
    SocialScreens::Context c;
    c.friends = friends_.get();
    c.stats = stats_.get();
    // The session's other players, then those met before.
    if (const net::lan::LanSession* s = lan_.session(); s && s->inSession() && lan_.online()) {
        for (const net::lan::SessionPlayer& p : s->players()) {
            if (p.profile && !p.mine()) c.players.push_back({p.profile, p.name});
        }
        c.inSession = true;
        c.hosting = s->hosting();
    }
    c.players.insert(c.players.end(), met_.begin(), met_.end());
    net::online::Matchmaking* m = play_ ? play_->matchmaking() : nullptr;
    if (c.inSession && c.hosting && m && m->ourPublicIp()) {
        c.gameIp = m->ourPublicIp();
        c.gamePort = m->ourPublicPort();
        c.location =
            net::online::FriendList::gameLocation(net::online::Game{}.name, c.gameIp, c.gamePort, int(hostedSession_));
    } else if (c.inSession && !c.hosting && joinedGame_.ip) {
        c.gameIp = joinedGame_.ip;
        c.gamePort = joinedGame_.port;
        c.location =
            net::online::FriendList::gameLocation(net::online::Game{}.name, c.gameIp, c.gamePort, int(joinedSession_));
    }
    return c;
}

void OnlineScreens::keepStatus(float seconds) {
    // ONLINE, or PLAYING with our game's location (docs/formats/online.md,
    // "Friends"); a change goes about a second later.
    const SocialScreens::Context c = socialContext();
    const std::string want = c.inSession ? "Playing|" + c.location : "Online";
    if (want == statusSent_) {
        statusWait_ = 1.0f;
        return;
    }
    statusWait_ -= seconds;
    if (statusWait_ > 0) return;
    statusSent_ = want;
    if (c.inSession) {
        account_->setStatus(2, "Playing", c.location);
    } else {
        account_->setStatus(1, "Online", "");
    }
}

void OnlineScreens::openSocial(play::FrontEndWindow& w, const std::string& name) {
    if (!social_) social_ = std::make_unique<SocialScreens>(strings_);
    SocialScreens::Context c = socialContext();
    const std::string n = core::toLower(name);
    if (n == "online_friends") social_->openFriends(w, c);
    if (n == "online_friend_options") social_->openFriendOptions(w, c);
    if (n == "online_players") social_->openPlayers(w, c);
    if (n == "online_player_options") social_->openPlayerOptions(w, c);
}

OnlineScreens::Ask OnlineScreens::stepSocial(play::FrontEndWindow& w, const std::string& name, frontend::UiCode code,
                                             frontend::UiSounds& sounds, float seconds) {
    if (!social_) return {};
    SocialScreens::Context c = socialContext();
    const std::string n = core::toLower(name);
    if (n == "online_friends") return socialAsk(social_->stepFriends(w, code, sounds, seconds, c), false);
    if (n == "online_friend_options") return socialAsk(social_->stepFriendOptions(w, code, sounds, c), false);
    if (n == "online_players") return socialAsk(social_->stepPlayers(w, code, sounds, seconds, c), true);
    if (n == "online_player_options") return socialAsk(social_->stepPlayerOptions(w, code, sounds, c), true);
    return {};
}

OnlineScreens::Ask OnlineScreens::questionAnswered(bool yes) {
    if (!social_) return {};
    SocialScreens::Context c = socialContext();
    return socialAsk(social_->answered(yes, c), false);
}

OnlineScreens::Ask OnlineScreens::socialAsk(const SocialScreens::Ask& a, bool players) {
    using K = SocialScreens::Ask::Kind;
    switch (a.kind) {
        case K::Back: {
            std::string to;
            to.swap(socialReturn_);
            if (to.empty()) return {"back", "", false, "", false};
            return {"", "", false, to, false};
        }
        case K::Options:
            return {"", "", false, players ? "online_player_options" : "online_friend_options", false};
        case K::List:
            return {"", "", false, players ? "online_players" : "online_friends", false};
        case K::Question:
            question_ = a.text;
            return {"", "online_ask", false, "", false};
        case K::Join: {
            // The friend's game looked up through the list server, then
            // joined (docs/formats/front-end.md, "Friends and players").
            const net::online::Friend* f = friends_ ? friends_->find(a.profile) : nullptr;
            net::online::GameSearch* search = play_ ? play_->search() : nullptr;
            if (!f || !f->ip || !search) {
                return {"", "online_game_gone", false, "online_friends", false};
            }
            if (net::lan::LanSession* s = lan_.session(); s && s->inSession()) s->leave();
            search->searchAt({f->ip, f->port});
            friendJoin_ = true;
            return {"", "online_joining", false, "", false};
        }
        case K::None:
            break;
    }
    return {};
}

OnlineScreens::Ask OnlineScreens::stepFriendJoin() {
    net::online::GameSearch* search = play_ ? play_->search() : nullptr;
    if (!search) {
        friendJoin_ = false;
        return {};
    }
    if (!search->found().empty() && search->found().front().server.hasKeys()) {
        friendJoin_ = false;
        const net::online::FoundGame g = search->found().front();
        search->cancel();
        return joinChecked(g);
    }
    if (!search->done()) return {};
    // "This game session is no longer available."
    friendJoin_ = false;
    Ask a;
    a.closeMessage = true;
    a.message = "online_game_gone";
    a.window = "online_friends";
    return a;
}

// --- SCOREBOARD ------------------------------------------------------------------------

void OnlineScreens::openScoreboard(play::FrontEndWindow& w) {
    if (!scoreboard_) {
        ScoreboardScreen::Data d;
        d.strings = &strings_;
        d.routes = [this](int district) { return lan_.custom().routesOf(district); };
        d.carName = [this](const std::string& car) { return lan_.custom().carName(car); };
        scoreboard_ = std::make_unique<ScoreboardScreen>(std::move(d));
    }
    scoreboard_->open(w);
}

OnlineScreens::Ask OnlineScreens::stepScoreboard(play::FrontEndWindow& w, frontend::UiCode code,
                                                 frontend::UiSounds& sounds, float seconds) {
    if (!scoreboard_ || !account_) return {};
    if (!network_) network_ = std::make_unique<net::online::SystemNetwork>(everyServerAt_);
    const net::online::Game game;
    const ScoreboardScreen::Ask a =
        scoreboard_->step(w, code, sounds, seconds, *network_, net::online::Servers::forDomain(game, domain_),
                          {account_->profileId(), nick_});
    if (a.back) return {"back", "", false, "", false};
    if (a.message != 0) {
        messageLine_ = a.message;
        return {"", "online_error", false, a.toMain ? "online_main" : "", false};
    }
    return {};
}

OnlineScreens::Ask OnlineScreens::noneFoundAnswered(bool yes) {
    if (!yes) return {};
    backdropChild_ = careerGame_ ? "online_career_create" : "online_arcade_create";
    return {"", "", false, "online_bg", false};
}

// --- SEARCH RESULTS ---------------------------------------------------------------------

void OnlineScreens::openResults(play::FrontEndWindow& w) {
    // The four columns move as one.
    for (const char* id : {"M_USED", "M_OPEN", "M_QUALITY"}) w.menus().follow(id, "M_HOST_NAME");
    resultsRefill_ = 0;
    fillResults(w);
}

void OnlineScreens::fillResults(play::FrontEndWindow& w) {
    frontend::Menu* hosts = w.menus().find("M_HOST_NAME");
    net::online::GameSearch* search = play_ ? play_->search() : nullptr;
    if (!hosts || !search) return;
    // The selection stays on its game (by its address).
    std::optional<net::Address> kept;
    if (const frontend::MenuItem* item = hosts->selectedItem(); item && size_t(item->value) < shownGames_.size())
        kept = shownGames_[size_t(item->value)];
    shownGames_.clear();
    std::vector<std::string> names, used, open, quality;
    std::vector<frontend::MenuItem> items;
    int select = 0;
    for (const net::online::FoundGame& g : search->found()) {
        if (!g.valid) continue;  // full, empty, or its keys unknown: no row
        if (kept && g.server.publicAddress == *kept) select = int(items.size());
        names.push_back(g.name.substr(0, 16));
        used.push_back(std::to_string(g.players));
        open.push_back(std::to_string(g.openSlots));
        quality.push_back(std::string(size_t(g.marks()), '+'));
        frontend::MenuItem item;
        // A career game the career cannot enter: greyed.
        item.enabled = !careerGame_ || careerPages_.rowEnabled(g);
        item.action = "game";
        item.value = float(shownGames_.size());
        items.push_back(item);
        shownGames_.push_back(g.server.publicAddress);
    }
    const std::pair<const char*, std::vector<std::string>*> columns[] = {
        {"M_HOST_NAME", &names}, {"M_USED", &used}, {"M_OPEN", &open}, {"M_QUALITY", &quality}};
    for (const auto& [id, captions] : columns) {
        w.screen().setMenuItems(id, *captions);
        if (frontend::Menu* m = w.menus().find(id)) {
            m->setItems(items);
            m->select(select);
        }
    }
    // ACCEPT only with a game to accept.
    for (const char* id : {"SEL_TEXT", "SEL_BUT"}) w.screen().setVisible(id, !items.empty());
    showDetails(w);
}

const net::online::FoundGame* OnlineScreens::selectedGame(play::FrontEndWindow& w) const {
    const frontend::Menu* hosts = w.menus().find("M_HOST_NAME");
    const frontend::MenuItem* item = hosts ? hosts->selectedItem() : nullptr;
    net::online::GameSearch* search = play_ ? play_->search() : nullptr;
    if (!item || !search || item->value < 0 || size_t(item->value) >= shownGames_.size()) return nullptr;
    for (const net::online::FoundGame& g : search->found()) {
        if (g.server.publicAddress == shownGames_[size_t(item->value)]) return &g;
    }
    return nullptr;
}

void OnlineScreens::showDetails(play::FrontEndWindow& w) const {
    scene::UiScreen& s = w.screen();
    const net::online::FoundGame* g = selectedGame(w);
    if (careerGame_) {
        careerPages_.showDetails(w, g);
        return;
    }
    if (!g) {
        for (const char* id : {"LEVEL", "MODS", "COLLISION", "M_STATUS"}) s.setText(id, "");
        return;
    }
    s.setText("M_STATUS", line(g->playing ? kRacing : kWaiting));
    s.setText("LEVEL", g->group == kAnyValue ? line(kAny)
                       : g->group == 7       ? line(kAllCars)
                                             : line(kFirstGroup + size_t(std::clamp(g->group, 0, 6))));
    s.setText("MODS", g->mods >= 0 && g->mods <= 2 ? line(kFirstMods + size_t(g->mods)) : line(kAny));
    s.setText("COLLISION", g->collision == 0 ? line(kYes + 1) : line(kYes));
}

OnlineScreens::Ask OnlineScreens::stepResults(play::FrontEndWindow& w, frontend::UiCode code,
                                              frontend::UiSounds& sounds, float seconds) {
    using C = frontend::UiCode;
    net::online::GameSearch* search = play_ ? play_->search() : nullptr;
    if (!search) return {};
    // The title: searching; then a game to choose, or none.
    bool any = false;
    for (const auto& f : search->found()) any = any || f.valid;
    w.screen().setText("TITLE", line(!search->done() ? kSearching : any ? kSelectGame : kNoGames));
    w.screen().setVisible("REFRESH", search->done());
    resultsRefill_ += seconds;
    if (code == C::Up || code == C::Down) resultsRefill_ = 0;
    if (resultsRefill_ >= 1.0f) {
        resultsRefill_ = 0;
        fillResults(w);
    }
    showDetails(w);
    if (code == C::Back) {
        sounds.play("CLICK");
        search->cancel();
        return {"back", "", false, "", false};
    }
    if (code == C::Select2 && search->done()) {
        // REFRESH: the search again.
        sounds.play("CLICK");
        if (careerGame_) {
            search->searchCareer(careerPages_.criteria(), false);
        } else {
            search->searchArcade(criteria_, false);
        }
        shownGames_.clear();
        fillResults(w);
        return {};
    }
    if (code == C::Select3) {
        sounds.play("CLICK");
        backdropChild_ = careerGame_ ? "online_career_create" : "online_arcade_create";
        return {"", "", false, "online_bg", false};
    }
    if (code != C::Select) return {};
    const net::online::FoundGame* g = selectedGame(w);
    if (!g) return {};
    sounds.play("CLICK");
    const net::online::FoundGame chosen = *g;
    search->cancel();
    return joinChecked(chosen);
}

} // namespace engstrom

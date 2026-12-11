#include "career_screens.h"

#include "career_text.h"
#include "core/log.h"
#include "core/text.h"
#include "game/career/career_save.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <exception>

namespace engstrom {

namespace {

// The career's rand() seed: a new one each run, as the game's start-up seed
// (from the clock); ENGSTROM_CAREER_SEED fixes it for scripted tests.
uint32_t careerSeed() {
    if (const char* fixed = std::getenv("ENGSTROM_CAREER_SEED")) return uint32_t(std::strtoul(fixed, nullptr, 10));
    return uint32_t(std::chrono::steady_clock::now().time_since_epoch().count());
}

} // namespace

CareerScreens::CareerScreens(std::string gameDir, const std::vector<std::string>& strings)
    : gameDir_(std::move(gameDir)), strings_(strings), random_(careerSeed()) {}

std::string CareerScreens::line(int n) const {
    return n >= 0 && size_t(n) < strings_.size() ? strings_[size_t(n)] : "";
}

bool CareerScreens::loadData() {
    if (data_) return true;
    try {
        data_ = game::career::loadCareerData(gameDir_);
        return true;
    } catch (const std::exception& e) {
        core::logWarning(std::string("career: ") + e.what());
        return false;
    }
}

CareerScreens::Entry CareerScreens::enter() {
    // docs/formats/career.md, "The screens": a career whose intro is over is
    // continued or begun again; otherwise a new one begins.
    if (!loadData()) return Entry::Failed;
    career_ = std::make_unique<game::career::Career>(data_, random_);
    careerOf_ = profileName();
    if (profile_.crew) career_->setPlayerCrew(profile_.crew());
    calendar_ = std::make_unique<CareerCalendar>(*career_, strings_);
    if (profile_.read) {
        if (const auto section = profile_.read()) {
            try {
                career_->load(game::career::readCareerSave(*section), readAdded());
                if (career_->state().introDone) {
#if ENGSTROM_DEV_TOOLS
                    // (Testing) ENGSTROM_CAREER_PINKSLIP=<crew>: a pink slip
                    // with that crew booked on the next free day, as its call
                    // would book it.
                    if (const char* crew = std::getenv("ENGSTROM_CAREER_PINKSLIP")) {
                        career_->addSpecialEvent(game::career::Career::Special::PinkSlip, std::atoi(crew),
                                                 career_->nextFreeDay());
                    }
                    // ENGSTROM_CAREER_COMPLETE: every rival at 1000 respect
                    // with its challenges won (the calendar then completes it).
                    if (std::getenv("ENGSTROM_CAREER_COMPLETE")) {
                        for (int c = 1; c < game::career::kCrews; ++c) {
                            game::career::CrewState& crew = career_->state().crews[size_t(c)];
                            crew.respect = std::max(crew.respect, 1000);
                            crew.challengeWon.fill(1);
                        }
                    }
                    // ENGSTROM_CAREER_MATES=<n>: crew mates up to n drivers,
                    // the garage's first car copied up to n cars.
                    if (const char* mates = std::getenv("ENGSTROM_CAREER_MATES")) {
                        game::career::CareerState& st = career_->state();
                        const int n = std::clamp(std::atoi(mates), 1, game::career::kMates);
                        for (int m = 1; m < game::career::kMates && st.player.mateCount < n; ++m) {
                            if (!st.mates[size_t(m)].joined) career_->addMate(m);
                        }
                        while (!st.garage.empty() && int(st.garage.size()) < n) st.garage.push_back(st.garage[0]);
                        career_->garageChanged();
                    }
#endif
                    return Entry::Continue;
                }
            } catch (const std::exception& e) {
                core::logWarning(std::string("career: the profile's career cannot be read: ") + e.what());
            }
        }
    }
    newGame();
    return Entry::Started;
}

void CareerScreens::newGame() {
    if (!career_) return;
    career_->startNew(profile_.name ? profile_.name() : std::string("Player"));
    core::logInfo("career: a new career");
}

std::vector<uint8_t> CareerScreens::newProfileCareer(const std::string& name, const game::career::PlayerCrew& crew,
                                                     int phone) {
    if (!loadData()) return {};
    game::career::Career career(data_, random_);
    career.setPlayerCrew(crew);
    career.state().phone.model = phone;
    career.startNew(name);
    // As the driver is saved: the intro not begun (CAREER then starts it).
    career.state().introDone = 0;
    return game::career::writeCareerSave(career.state());
}

game::career::AddedCarsSave CareerScreens::readAdded() {
    game::career::AddedCarsSave added = profile_.readAdded ? profile_.readAdded() : game::career::AddedCarsSave{};
    hadGearboxes_ = added.gearboxes.has_value();
    return added;
}

bool CareerScreens::save() {
    if (!career_ || !profile_.write) return false;
    if (!profile_.write(game::career::writeCareerSave(career_->state()))) return false;
    if (profile_.writeAdded) {
        // Only what there is: a profile without added cars or gearbox
        // variants keeps its sections as they are.
        const game::career::CareerData& d = career_->data();
        game::career::AddedCarsSave added;
        if (d.cars.size() > size_t(game::career::kCarTable)) {
            added.toolEntry = game::career::writeToolCarsEntry(career_->state().player, d);
            added.own = game::career::writeAddedCars(career_->state(), d);
        }
        if (hadGearboxes_ || game::career::hasGearboxVariants(career_->state())) {
            added.gearboxes = game::career::writeGearboxEntry(career_->state());
            hadGearboxes_ = true;
        }
        if (added.toolEntry || added.own || added.gearboxes) profile_.writeAdded(added);
    }
    return true;
}

bool CareerScreens::loadSaved() {
    // (Another profile's career open: the profile's own read instead.)
    if (career_ && careerOf_ == profileName()) return true;
    if (!profile_.read || !loadData()) return false;
    const auto section = profile_.read();
    if (!section) return false;
    try {
        auto career = std::make_unique<game::career::Career>(data_, random_);
        if (profile_.crew) career->setPlayerCrew(profile_.crew());
        career->load(game::career::readCareerSave(*section), readAdded());
        career_ = std::move(career);
        careerOf_ = profileName();
        calendar_ = std::make_unique<CareerCalendar>(*career_, strings_);
    } catch (const std::exception& e) {
        core::logWarning(std::string("career: the profile's career could not be read: ") + e.what());
        return false;
    }
    return true;
}

game::career::Career* CareerScreens::onlineCareer() {
    if (!loadSaved() || !career_->state().introDone) return nullptr;
    return career_.get();
}

bool CareerScreens::cheat(const std::function<void(game::career::Career&, const std::string& playerName)>& apply) {
    if (!loadSaved()) return false;
    apply(*career_, profile_.name ? profile_.name() : std::string());
    return save();
}

void CareerScreens::showHeader(play::FrontEndWindow& w) {
    // Cash and the date (docs/formats/career.md, "The hub").
    const game::career::CareerState& s = career_->state();
    w.screen().setText("CASH", careerMoney(s.player.money));
    w.screen().setText("DATE", careerDate(s.clock.today, strings_));
}

int CareerScreens::openHub(play::FrontEndWindow& w) {
    if (!career_) return 0;
    noticeLine_ = career_->hubOpened();
    showHeader(w);
    // WORKSHOP only with cars in the garage.
    if (frontend::Menu* menu = w.menus().find("MENU")) {
        const int workshop = menu->find("Workshop");
        if (workshop >= 0) menu->setEnabled(workshop, !career_->state().garage.empty());
    }
    return noticeLine_;
}

} // namespace engstrom

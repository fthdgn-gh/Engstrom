#include "career_screens.h"

#include "core/log.h"
#include "core/text.h"
#include "game/career/career_save.h"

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
    if (profile_.read) {
        if (const auto section = profile_.read()) {
            try {
                career_->load(game::career::readCareerSave(*section));
                if (career_->state().introDone) return Entry::Continue;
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

bool CareerScreens::save() {
    if (!career_ || !profile_.write) return false;
    return profile_.write(game::career::writeCareerSave(career_->state()));
}

void CareerScreens::showHeader(play::FrontEndWindow& w) {
    // Cash and the date (docs/formats/career.md, "The hub").
    const game::career::CareerState& s = career_->state();
    w.screen().setText("CASH", "$" + core::withThousands(s.player.money));
    const int day = s.clock.today.day + 1;
    const int tens = day % 100 / 10, ones = day % 10;
    const char* suffix = tens == 1 ? "th" : ones == 1 ? "st" : ones == 2 ? "nd" : ones == 3 ? "rd" : "th";
    w.screen().setText("DATE", std::to_string(day) + suffix + " " + line(128 + s.clock.today.month % 12));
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

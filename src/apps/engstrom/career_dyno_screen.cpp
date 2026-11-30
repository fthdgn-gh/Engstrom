#include "career_dyno_screen.h"

#include "core/log.h"
#include "core/text.h"
#include "game/career/career_cars.h"
#include "game/career/career_race.h"
#include "game/race/race_car.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace engstrom {

namespace {

std::string threeDigits(int v) {
    char text[16];
    std::snprintf(text, sizeof text, "%03d", v);
    return text;
}

// An element's own caption with `more` after it.
void appendCaption(scene::UiScreen& s, const std::string& id, const std::string& more) {
    const assets::UiElement* e = s.window().find(id);
    const assets::UiProperty* cap = e ? e->find("Caption") : nullptr;
    const int line = cap && !cap->values.empty() ? std::atoi(cap->values[0].c_str()) : -1;
    s.setText(id, s.caption(line) + more);
}

void showAll(scene::UiScreen& s, const std::string& part, bool on) {
    for (const assets::UiElement& e : s.window().elements) {
        if (e.id.find(part) != std::string::npos) s.setVisible(e.id, on);
    }
}

} // namespace

CareerDynoScreen::CareerDynoScreen(gfx::Device& device, std::string gameDir, const std::vector<std::string>& strings,
                                   bool widescreen)
    : device_(device), gameDir_(std::move(gameDir)), strings_(strings), widescreen_(widescreen) {}

CareerDynoScreen::~CareerDynoScreen() = default;

std::string CareerDynoScreen::line(int n) const {
    return n >= 0 && size_t(n) < strings_.size() ? strings_[size_t(n)] : std::string();
}

void CareerDynoScreen::say(play::FrontEndWindow& w, int n) {
    w.screen().setText("MSG", line(n));
}

void CareerDynoScreen::open(play::FrontEndWindow& w, game::career::Career& career, int car, bool mph) {
    career_ = &career;
    car_ = car;
    mph_ = mph;
    scene::UiScreen& s = w.screen();
    dyno_.reset();
    s.setView("FRAME_CAR3D", nullptr);
    view_.reset();
    if (car < 0 || size_t(car) >= career.state().garage.size()) return;
    const game::career::CareerData& d = career.data();
    const game::career::CarRecord& r = career.state().garage[size_t(car)];
    const std::string id = d.cars[size_t(game::career::recordCar(r, d))].id;
    // The car as the record has it: its parts, chip and gears.
    try {
        game::FittedParts parts;
        for (int c = 0; c < game::career::kSlots; ++c) parts.slot[size_t(c)] = r.parts[size_t(c)];
        parts.gearSlider = r.gearSlider;
        parts.chip = r.chip;
        parts.nitroTank = r.nitroTank;
        const game::RaceCar raceCar = game::loadRaceCar(gameDir_, id, parts, d.parts.get());
        dyno_ = std::make_unique<game::career::Dynamometer>(raceCar, mph, career.random());
    } catch (const std::exception& e) {
        core::logWarning(std::string("dynamometer: ") + e.what());
    }
    view_ = std::make_unique<play::ShowroomView>(device_, gameDir_, widescreen_, play::ShowroomView::Kind::Dyno, id,
                                                 game::career::recordLook(r, d));
    play::ShowroomView* view = view_.get();
    s.setView("FRAME_CAR3D",
              [view](gfx::Device& dev, const scene::UiScreen::ViewRect& rect) { view->draw(dev, rect); });
    shown_ = game::career::Dynamometer::State::Ready;
    curveFrames_ = 0;
    say(w, 97);  // START DYNO TEST
    showAll(s, "DATA_", false);
    showAll(s, "RESULT_", false);
    showAll(s, "SEL_", true);
    s.setLines({});
    // The units: MPH and lb·ft, or KPH and N·m; power in bhp.
    s.setText("DATA_SPEED_TEXT", line(mph ? 1494 : 1495));
    appendCaption(s, "RESULT_SPEEDTEXT", " (" + line(mph ? 1494 : 1495) + ")");
    appendCaption(s, "DATA_TORQUE_TEXT", mph ? " (lbft)" : " (NM)");
    appendCaption(s, "RESULT_TORQUETEXT", mph ? " (lbft)" : " (NM)");
    appendCaption(s, "DATA_BHP_TEXT", " (" + line(484) + ")");
    appendCaption(s, "RESULT_BHPTEXT", " (" + line(484) + ")");
}

void CareerDynoScreen::animate(float seconds) {
    if (view_) view_->step(seconds);
}

bool CareerDynoScreen::step(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds, float seconds) {
    using C = frontend::UiCode;
    using S = game::career::Dynamometer::State;
    scene::UiScreen& s = w.screen();
    if (code == C::Back) {
        sounds.play("CLICK");
        return true;
    }
    if (!dyno_) return code == C::Select;
    if (code == C::Select && dyno_->state() == S::Ready) {
        // The run starts: the live panel in, the buttons out.
        sounds.play("CLICK");
        dyno_->start();
        showAll(s, "DATA_", true);
        showAll(s, "SEL_", false);
    } else if (code == C::Select && dyno_->state() == S::Done) {
        sounds.play("CLICK");
        return true;
    }
    dyno_->step(seconds);
    if (view_) view_->pose(dyno_->vehicle(), seconds);
    if (dyno_->takeWarning()) sounds.play("WARNING");
    // The readouts.
    s.setText("DATA_REVS", threeDigits(dyno_->rpm()));
    s.setText("DATA_MAXREVS", threeDigits(dyno_->maxRpm()));
    s.setText("DATA_GEAR", dyno_->gear());
    s.setText("DATA_SPEED", threeDigits(dyno_->speed()));
    s.setText("DATA_MAXSPEED", threeDigits(dyno_->maxSpeed()));
    s.setText("DATA_TORQUE", threeDigits(dyno_->torque()));
    s.setText("DATA_MAXTORQUE", threeDigits(dyno_->maxTorque()));
    s.setText("DATA_BHP", threeDigits(dyno_->power()));
    s.setText("DATA_MAXBHP", std::to_string(dyno_->maxPower()));
    // The messages as the run goes on.
    if (dyno_->state() != shown_) {
        shown_ = dyno_->state();
        if (shown_ == S::Initializing) say(w, 98);  // INITIALIZING
        if (shown_ == S::Analyzing) say(w, 99);     // ANALYZING
        if (shown_ == S::Complete) say(w, 100);     // RUN COMPLETE
        if (shown_ == S::Done) results(w);
    }
    if (shown_ == S::Done) drawCurves(w);
    return false;
}

void CareerDynoScreen::results(play::FrontEndWindow& w) {
    scene::UiScreen& s = w.screen();
    say(w, 101);  // EXIT DYNO
    showAll(s, "SEL_", true);
    showAll(s, "DATA", false);
    showAll(s, "RESULT_", true);
    s.setText("RESULT_SPEED", threeDigits(dyno_->maxSpeed()));
    s.setText("RESULT_TORQUE", threeDigits(dyno_->maxTorque()));
    s.setText("RESULT_BHP", std::to_string(dyno_->maxPower()));
    char rev[16];
    std::snprintf(rev, sizeof rev, "%04d", dyno_->peakPowerRpm());
    s.setText("RESULT_BHPREV", rev);
    // The last run (---: none yet), then this run kept as the car's.
    game::career::CarRecord& r = career_->state().garage[size_t(car_)];
    const auto old = [](float v) { return v <= -1.0f ? std::string("---") : threeDigits(int(std::nearbyint(v))); };
    s.setText("RESULT_SPEED_OLD", old(r.dynoSpeed));
    s.setText("RESULT_BHP_OLD", old(r.dynoPower));
    s.setText("RESULT_TORQUE_OLD", old(r.dynoTorque));
    s.setText("RESULT_KEY5", line(1600));  // LAST RUN
    r.dynoSpeed = dyno_->topSpeed();
    r.dynoPower = dyno_->topPower();
    r.dynoTorque = dyno_->topTorque();
    career_->garageChanged();
}

void CareerDynoScreen::drawCurves(play::FrontEndWindow& w) {
    // The torque and power curves draw in a sample a frame (StatGraph: to
    // come; the port draws nothing yet).
    (void)w;
    ++curveFrames_;
}

} // namespace engstrom

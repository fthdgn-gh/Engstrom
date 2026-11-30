#include "career_dyno_screen.h"

#include "core/log.h"
#include "core/text.h"
#include "game/career/career_cars.h"
#include "game/career/career_race.h"
#include "game/race/race_car.h"

#include <algorithm>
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

CareerDynoScreen::~CareerDynoScreen() {
    stopEngine();
}

std::string CareerDynoScreen::line(int n) const {
    return n >= 0 && size_t(n) < strings_.size() ? strings_[size_t(n)] : std::string();
}

void CareerDynoScreen::say(play::FrontEndWindow& w, int n) {
    w.screen().setText("MSG", line(n));
}

void CareerDynoScreen::open(play::FrontEndWindow& w, game::career::Career& career, int car, bool mph, float sfx) {
    career_ = &career;
    car_ = car;
    mph_ = mph;
    sfx_ = sfx;
    scene::UiScreen& s = w.screen();
    stopEngine();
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
        // Its engine bank as in a race: the "b" one with an exhaust fitted.
        const assets::CarDef* def = d.cars[size_t(game::career::recordCar(r, d))].def;
        const std::string bank = def && !def->engineSound.empty() ? def->engineSound : id;
        startEngine(bank + (r.parts[size_t(assets::PartCategory::Exhaust)] >= 0 ? "b" : ""));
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
        stopEngine();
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
        stopEngine();
        return true;
    }
    dyno_->step(seconds);
    soundEngine(seconds);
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

void CareerDynoScreen::startEngine(const std::string& bank) {
    // docs/formats/career.md, "Dynamometer": the engine heard from the
    // dyno's camera, at its full volume.
    mixer_ = std::make_unique<audio::Mixer>();
    output_ = audio::openOutput(*mixer_);
    if (!output_->active()) return;
    bank_ = game::loadEngineBank(*mixer_, gameDir_, bank);
    if (bank_) engine_ = std::make_unique<game::EngineVoices>(*mixer_, *bank_, dyno_->vehicle(), true, 1, 0);
}

void CareerDynoScreen::stopEngine() {
    engine_.reset();
    if (bank_ && mixer_) game::destroyEngineBank(*mixer_, *bank_);
    bank_.reset();
    output_.reset();
    mixer_.reset();
}

void CareerDynoScreen::soundEngine(float seconds) {
    if (!engine_ || !dyno_) return;
    engine_->sound().update(dyno_->vehicle(), seconds, false);
    const float rate = float(std::max(engine_->bank().sampleRate, 1u));
    engine_->forEach([&](audio::VoiceId voice, float volume, int pitch) {
        // The pitch as a playback rate (48000 as recorded, 48 kHz at most),
        // as in a race.
        audio::VoiceParams p;
        p.loop = true;
        p.volume = std::clamp(volume, 0.0f, 1.0f) * sfx_;
        p.pitch = std::min(rate * float(pitch) / 48000.0f, 48000.0f) / rate;
        mixer_->set(voice, p);
    });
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
    // docs/formats/career.md, "Dynamometer": 1-pixel lines in 640 x 480
    // units from (130, 342), a sample each 2 across, up by the value x 136 /
    // (the top x 1.2); torque blue, power yellow, each segment's black
    // shadow (+3, +2) under it where its end is not 0; a faint baseline in
    // the screen's own pixels. One more sample shows each frame (the
    // port's 1/60 s step).
    const int count = dyno_->sampleCount();
    curveFrames_ = std::min(curveFrames_ + 1, count);
    std::vector<scene::UiScreen::Line> lines;
    const auto line = [&](float x1, float y1, float x2, float y2, uint32_t argb, bool pixels) {
        scene::UiScreen::Line l;
        l.x1 = pixels ? x1 : x1 / 640.0f, l.y1 = pixels ? y1 : y1 / 480.0f;
        l.x2 = pixels ? x2 : x2 / 640.0f, l.y2 = pixels ? y2 : y2 / 480.0f;
        for (int k = 0; k < 3; ++k) l.colour[k] = float((argb >> (16 - 8 * k)) & 0xff) / 255.0f;
        l.colour[3] = float(argb >> 24) / 255.0f;
        l.width = 1.0f;
        l.shadow = false;
        l.pixels = pixels;
        lines.push_back(l);
    };
    line(130.0f, 342.0f, 2.0f * float(count), 342.0f, 0x80ffffffu, true);
    struct Series {
        const std::vector<float>* samples;
        float top;
        uint32_t colour;
    };
    const Series series[2] = {{&dyno_->torqueSamples(), dyno_->topTorque(), 0xff4eacd4u},
                              {&dyno_->powerSamples(), dyno_->topPower(), 0xffffff00u}};
    for (const Series& s : series) {
        const float scale = s.top > 0.0f ? 136.0f / (s.top * 1.2f) : 0.0f;
        const auto value = [&](int k) { return size_t(k) < s.samples->size() ? (*s.samples)[size_t(k)] : 0.0f; };
        for (int k = 0; k + 1 < curveFrames_; ++k) {
            const float x1 = 130.0f + 2.0f * float(k), x2 = x1 + 2.0f;
            const float y1 = 342.0f - value(k) * scale, y2 = 342.0f - value(k + 1) * scale;
            if (value(k + 1) != 0.0f) line(x1 + 3.0f, y1 + 2.0f, x2 + 3.0f, y2 + 2.0f, 0xff000000u, false);
            line(x1, y1, x2, y2, s.colour, false);
        }
    }
    w.screen().setLines(std::move(lines));
}

} // namespace engstrom

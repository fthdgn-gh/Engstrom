#include "career_test_drive_scene.h"

#include "core/log.h"
#include "game/career/career_cars.h"
#include "game/career/career_race.h"
#include "game/race/race_car.h"

namespace engstrom {

void CareerTestDriveScene::open(play::FrontEndWindow& w, game::career::Career& career, int car, float sfx) {
    close();
    sfx_ = sfx;
    const game::career::CareerData& d = career.data();
    const std::vector<game::career::CarRecord>& garage = career.state().garage;
    // The cars: the last event's (Open: which the game shows when no event
    // has been travelled to since the career was loaded, and whether it
    // shows the car driven: docs/formats/career.md, "Test drive").
    std::vector<int> shown;
    for (int i : career.lastEligible) {
        if (i >= 0 && size_t(i) < garage.size()) shown.push_back(i);
    }
    if (shown.empty() && car >= 0 && size_t(car) < garage.size()) shown.push_back(car);
    if (shown.size() > 4) shown.resize(4);
    std::vector<game::RaceCar> cars;
    std::vector<play::TestDriveView::Car> looks;
    std::string firstBank;
    for (int i : shown) {
        const game::career::CarRecord& r = garage[size_t(i)];
        const int table = game::career::recordCar(r, d);
        const std::string id = d.cars[size_t(table)].id;
        try {
            cars.push_back(game::loadRaceCar(gameDir_, id, game::career::recordParts(r, false), d.parts.get()));
        } catch (const std::exception& e) {
            core::logWarning(std::string("test drive scene: ") + e.what());
            continue;
        }
        looks.push_back({id, game::career::recordLook(r, d)});
        if (firstBank.empty()) {
            // Its engine bank as in a race: the "b" one with an exhaust.
            const assets::CarDef* def = d.cars[size_t(table)].def;
            const std::string bank = def && !def->engineSound.empty() ? def->engineSound : id;
            firstBank = bank + (r.parts[size_t(assets::PartCategory::Exhaust)] >= 0 ? "b" : "");
        }
    }
    std::vector<const game::RaceCar*> pointers;
    for (const game::RaceCar& c : cars) pointers.push_back(&c);
    scene_ = std::make_unique<game::career::TestDriveScene>(pointers);
    view_ = std::make_unique<play::TestDriveView>(device_, gameDir_, widescreen_, looks, "showroom");
    play::TestDriveView* view = view_.get();
    w.screen().setView("CAR3D",
                       [view](gfx::Device& dev, const scene::UiScreen::ViewRect& rect) { view->draw(dev, rect); });
    if (scene_->carCount() > 0 && !firstBank.empty()) engine_.start(gameDir_, firstBank, scene_->vehicle(0));
}

void CareerTestDriveScene::close() {
    engine_.stop();
    scene_.reset();
    view_.reset();
}

CareerTestDriveScene::Result CareerTestDriveScene::step(frontend::UiCode code, frontend::UiSounds& sounds,
                                                        float seconds) {
    using C = frontend::UiCode;
    if (!scene_) return code == C::Back ? Result::Back : Result::None;
    scene_->step(seconds);
    for (int i = 0; i < scene_->carCount(); ++i) view_->pose(i, scene_->vehicle(i), seconds);
    view_->setCamera(scene_->eye(), scene_->lookAt());
    if (scene_->carCount() > 0) engine_.update(scene_->vehicle(0), seconds, scene_->engineLevel() * sfx_);
    if (code == C::Back) {
        sounds.play("CLICK");
        engine_.stop();
        return Result::Back;
    }
    if (code == C::Select) {
        sounds.play("CLICK");
        scene_->select();
    }
    if (scene_->done()) {
        engine_.stop();
        return Result::Drive;
    }
    return Result::None;
}

} // namespace engstrom

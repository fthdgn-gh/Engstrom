#pragma once

// The workshop's car as the shops change it: the car rebuilt in the garage
// view with its record's look. Built at most ten times a second (a colour
// chart's cursor changes it every 0.03 s), always ending on the latest look.

#include "game/career/career.h"
#include "game/career/career_race.h"
#include "play/showroom_view.h"

namespace engstrom {

class GaragePreview {
public:
    void use(game::career::Career& career, int car, play::ShowroomView* view) {
        career_ = &career;
        car_ = car;
        view_ = view;
        pending_ = false;
        since_ = kGap;
    }
    // The garage view went (CareerCarMenu::releaseView).
    void forgetView() { view_ = nullptr; }
    // The record's look changed.
    void changed() {
        pending_ = true;
        build();
    }
    // Time passes (each frame).
    void step(float seconds) {
        since_ += seconds;
        build();
    }

private:
    static constexpr float kGap = 0.1f;
    void build() {
        if (!pending_ || since_ < kGap || !view_ || !career_ || car_ < 0) return;
        view_->setLook(game::career::recordLook(career_->state().garage[size_t(car_)], career_->data()));
        pending_ = false;
        since_ = 0;
    }

    game::career::Career* career_ = nullptr;
    int car_ = -1;
    play::ShowroomView* view_ = nullptr;
    bool pending_ = false;
    float since_ = kGap;
};

} // namespace engstrom

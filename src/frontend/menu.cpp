#include "frontend/menu.h"

#include "core/text.h"

#include <algorithm>
#include <cmath>

namespace frontend {

namespace {

constexpr float kEase = 10.0f;          // the highlight's easing rate, per second
constexpr float kRowsPerSecond = 8.0f;  // the slide-in
constexpr float kPulseFrom = 0.2f;      // the pulse restarts at 1 below this

} // namespace

void Menu::setItems(std::vector<MenuItem> items) {
    items_ = std::move(items);
    select(selected_);
}

void Menu::setEnabled(int index, bool enabled) {
    if (index >= 0 && index < int(items_.size())) items_[size_t(index)].enabled = enabled;
}

void Menu::select(int index) {
    selected_ = items_.empty() ? 0 : std::clamp(index, 0, int(items_.size()) - 1);
    position_ = float(selected_);
    keepInView();
}

const MenuItem* Menu::selectedItem() const {
    return items_.empty() ? nullptr : &items_[size_t(selected_)];
}

int Menu::find(const std::string& action) const {
    const std::string want = core::toLower(action);
    for (size_t i = 0; i < items_.size(); ++i) {
        if (core::toLower(items_[i].action) == want) return int(i);
    }
    return -1;
}

void Menu::restartSlideIn() {
    revealed_ = 0.0f;
}

void Menu::finishSlideIn() {
    revealed_ = float(items_.size());
}

void Menu::keepInView() {
    if (visibleRows_ <= 0) {
        top_ = 0;
        return;
    }
    if (selected_ < top_) top_ = selected_;
    if (selected_ >= top_ + visibleRows_) top_ = selected_ - visibleRows_ + 1;
}

Menu::Step Menu::step(UiCode code, float seconds) {
    Step out;
    const int count = int(items_.size());
    // The selection: a vertical menu moves with up and down to the next
    // enabled item; a horizontal one with left and right, disabled or not.
    // Neither wraps.
    int next = selected_;
    if (vertical_ && (code == UiCode::Up || code == UiCode::Down)) {
        const int dir = code == UiCode::Up ? -1 : 1;
        for (int i = selected_ + dir; i >= 0 && i < count; i += dir) {
            if (items_[size_t(i)].enabled) {
                next = i;
                break;
            }
        }
    } else if (!vertical_ && (code == UiCode::Left || code == UiCode::Right)) {
        next = std::clamp(selected_ + (code == UiCode::Left ? -1 : 1), 0, std::max(0, count - 1));
    }
    if (next != selected_) {
        selected_ = next;
        out.moved = true;
        pulse_ = 1.0f;
        keepInView();
    }
    // The highlight eases toward the selection.
    position_ += (float(selected_) - position_) * std::min(1.0f, seconds * kEase);
    // The rows come in one after another; one swoosh as each starts.
    if (revealed_ < float(count)) {
        const float before = revealed_;
        revealed_ = std::min(float(count), revealed_ + seconds * kRowsPerSecond);
        // Row i has started once revealed_ is past i.
        out.swooshes = int(std::ceil(revealed_)) - int(std::ceil(before));
    }
    // The pulse of textured items.
    pulse_ -= seconds;
    if (pulse_ < kPulseFrom) pulse_ = 1.0f;
    return out;
}

float Menu::rowShift(int i) const {
    return std::max(0.0f, 1.0f - (revealed_ - float(i)));
}

} // namespace frontend

#include "frontend/menu.h"

#include "core/text.h"

#include <algorithm>
#include <cmath>

namespace frontend {

namespace {

constexpr float kEase = 10.0f;          // the highlight's easing rate, per second
constexpr float kRowsPerSecond = 8.0f;  // the slide-in
constexpr float kDipRate = 3.0f;        // the selected caption's dim, per second
constexpr float kMaxStep = 0.1f;        // the frame time the game caps its timers at

bool hasCaption(const MenuItem& item) {
    return !item.caption.empty() && item.caption != "-1";
}

} // namespace

void Menu::setItems(std::vector<MenuItem> items) {
    items_ = std::move(items);
    select(selected_);
}

void Menu::setEnabled(int index, bool enabled) {
    if (index >= 0 && index < int(items_.size())) items_[size_t(index)].enabled = enabled;
}

void Menu::select(int index) {
    // Out of range: the first item, as the game does.
    selected_ = index >= 0 && index < int(items_.size()) ? index : 0;
    position_ = float(selected_);
    scrollTo(selected_);
    scrolling_ = false;
}

bool Menu::moveTo(int index) {
    if (index < 0 || index >= int(items_.size()) || index == selected_ || !items_[size_t(index)].enabled) return false;
    selected_ = index;
    scrollTo(selected_);
    return true;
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
    swooshed_ = 1;
}

void Menu::finishSlideIn() {
    revealed_ = float(items_.size());
}

void Menu::scrollTo(int selected) {
    // Moving past the rows in view scrolls: below them the top row becomes
    // the selection less the rows kept, above them the selection.
    scrolling_ = false;
    if (visibleRows_ <= 0) {
        top_ = 0;
        return;
    }
    if (selected > top_ + visibleRows_) {
        top_ = selected - visibleRows_;
        scrolling_ = true;
    } else if (selected < top_) {
        top_ = selected;
        scrolling_ = true;
    }
}

float Menu::captionAlpha() const {
    if (!highlightAnimated_) return 1.0f;
    return std::clamp(std::fabs(dip_) + 0.25f, 0.25f, 1.0f);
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
        scrollTo(selected_);
    }
    const float dt = std::clamp(seconds, 0.0f, kMaxStep);
    // The highlight eases toward the selection.
    position_ += (float(selected_) - position_) * dt * kEase;
    // The rows come in one after another; a swoosh as each captioned row
    // is in (the first when one whole row is).
    revealed_ = std::min(float(count), revealed_ + dt * kRowsPerSecond);
    while (swooshed_ <= count && revealed_ >= float(swooshed_)) {
        if (hasCaption(items_[size_t(swooshed_ - 1)]) && float(swooshed_) < swooshLimit_) ++out.swooshes;
        ++swooshed_;
    }
    // The selected caption's dim: down at 3 a second, back to 1 past -1.
    dip_ -= dt * kDipRate;
    if (dip_ < -1.0f) dip_ = 1.0f;
    return out;
}

float Menu::rowShift(int i) const {
    return std::max(0.0f, 1.0f - (revealed_ - float(i)));
}

} // namespace frontend

#include "frontend/ui_sounds.h"

#include "core/text.h"

namespace frontend {

namespace {

constexpr double kGap = 0.05;  // seconds before the same sound plays again

} // namespace

void UiSounds::play(const std::string& name) {
    const std::string key = core::toLower(name);
    const auto it = last_.find(key);
    if (it != last_.end() && now_ - it->second < kGap) return;
    last_[key] = now_;
    if (play_) play_(name);
}

} // namespace frontend

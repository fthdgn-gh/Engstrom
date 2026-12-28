#include "game/arcade/arcade_progress.h"

#include "core/text.h"

#include <algorithm>
#include <cmath>

namespace game {

namespace {

constexpr int kRacesPerSeries = 5;
constexpr int kToOpenNext = 3;  // races of a series won to open the next

} // namespace

ArcadeProgress::ArcadeProgress(const assets::ArcadeRaces& races, const std::vector<int>& chains,
                               const std::vector<Kind>& kinds)
    : extremeLast_(!kinds.empty()) {
    // The races fill series of five in file order (the number after [Race]
    // is not used).
    for (const assets::ArcadeRace& r : races.races) {
        if (series_.empty() || int(series_.back().races.size()) == kRacesPerSeries) {
            Series s;
            s.kind = r.extremeNitro ? Kind::ExtremeNitro : r.developer ? Kind::Developer : Kind::Normal;
            if (!kinds.empty()) s.kind = series_.size() < kinds.size() ? kinds[series_.size()] : Kind::Normal;
            if (series_.size() < chains.size()) s.chain = chains[series_.size()];
            series_.push_back(s);
        }
        series_.back().races.push_back({&r, true, false});
    }
    for (size_t s = 0; s < series_.size(); ++s) {
        bool first = kinds.empty() || series_[s].kind == Kind::Normal;
        for (size_t before = 0; before < s; ++before) first = first && series_[before].chain != series_[s].chain;
        if (!first) continue;
        for (size_t i = 0; i < 4 && i < series_[s].races.size(); ++i) series_[s].races[i].locked = false;
    }
}

int ArcadeProgress::nextInChain(int series) const {
    for (int s = series + 1; s < seriesCount(); ++s) {
        if (series_[size_t(s)].kind == Kind::Normal && series_[size_t(s)].chain == series_[size_t(series)].chain)
            return s;
    }
    return -1;
}

bool ArcadeProgress::load(const assets::ArcadeSave& save) {
    if (save.series.size() != series_.size()) return false;
    for (size_t s = 0; s < series_.size(); ++s) {
        for (size_t r = 0; r < series_[s].races.size() && r < save.series[s].size(); ++r) {
            series_[s].races[r].locked = save.series[s][r].locked;
            series_[s].races[r].completed = save.series[s][r].completed;
        }
    }
    developerOpen_ = save.developerOpen;
    extremeOpen_ = save.extremeOpen;
    return true;
}

void ArcadeProgress::unlockAll() {
    for (Series& s : series_) {
        for (Race& r : s.races) r.locked = false;
    }
    developerOpen_ = extremeOpen_ = true;
}

void ArcadeProgress::openExtreme() {
    extremeOpen_ = true;
    for (Series& s : series_) {
        if (s.kind != Kind::ExtremeNitro) continue;
        for (int i = 0; i < kRacesPerSeries - 1 && i < int(s.races.size()); ++i) s.races[size_t(i)].locked = false;
    }
}

void ArcadeProgress::store(assets::ArcadeSave& save) const {
    save.series.resize(series_.size());
    for (size_t s = 0; s < series_.size(); ++s) {
        for (size_t r = 0; r < save.series[s].size(); ++r) {
            const bool known = r < series_[s].races.size();
            save.series[s][r].locked = !known || series_[s].races[r].locked;
            save.series[s][r].completed = known && series_[s].races[r].completed;
        }
    }
    save.developerOpen = developerOpen_;
    save.extremeOpen = extremeOpen_;
}

ArcadeProgress::Kind ArcadeProgress::kind(int series) const {
    return series >= 0 && series < seriesCount() ? series_[size_t(series)].kind : Kind::Normal;
}

bool ArcadeProgress::shown(int series) const {
    switch (kind(series)) {
        case Kind::Developer:
            return developerOpen_;
        case Kind::ExtremeNitro:
            return extremeOpen_;
        case Kind::Normal:
            return series >= 0 && series < seriesCount();
    }
    return false;
}

bool ArcadeProgress::locked(int series, int race) const {
    const assets::ArcadeRace* r = this->race(series, race);
    return !r || series_[size_t(series)].races[size_t(race)].locked;
}

bool ArcadeProgress::completed(int series, int race) const {
    return this->race(series, race) && series_[size_t(series)].races[size_t(race)].completed;
}

int ArcadeProgress::completedCount(int series) const {
    int n = 0;
    for (int i = 0; i < kRacesPerSeries; ++i) n += completed(series, i);
    return n;
}

int ArcadeProgress::firstToPlay(int series) const {
    for (int i = 0; i < kRacesPerSeries; ++i) {
        if (race(series, i) && !completed(series, i) && !locked(series, i)) return i;
    }
    return 0;
}

const assets::ArcadeRace* ArcadeProgress::race(int series, int race) const {
    if (series < 0 || series >= seriesCount() || race < 0) return nullptr;
    const auto& races = series_[size_t(series)].races;
    return race < int(races.size()) ? races[size_t(race)].data : nullptr;
}

bool ArcadeProgress::allDone(std::initializer_list<Kind> kinds) const {
    for (const Series& s : series_) {
        if (std::find(kinds.begin(), kinds.end(), s.kind) == kinds.end()) continue;
        for (const Race& r : s.races) {
            if (!r.completed) return false;
        }
    }
    return true;
}

ArcadeProgress::News ArcadeProgress::won(int series, int race) {
    News news;
    if (!this->race(series, race)) return news;
    Series& s = series_[size_t(series)];
    const bool wasAllDone = allNormalDone();
    const int last = kRacesPerSeries - 1;
    if (race == last && !s.races[size_t(last)].completed) news.seriesComplete = true;
    s.races[size_t(race)].completed = true;
    // Races 1-4 all done: race 5 opens.
    if (int(s.races.size()) == kRacesPerSeries && s.races[size_t(last)].locked) {
        bool firstFour = true;
        for (int i = 0; i < last; ++i) firstFour = firstFour && s.races[size_t(i)].completed;
        if (firstFour) {
            s.races[size_t(last)].locked = false;
            news.finalRaceUnlocked = true;
        }
    }
    // Three of five: the next normal series opens (its races 1-4).
    const int next = nextInChain(series);
    if (next >= 0 && s.kind == Kind::Normal && series_[size_t(next)].races[0].locked &&
        completedCount(series) >= kToOpenNext) {
        for (int i = 0; i < last && i < int(series_[size_t(next)].races.size()); ++i) {
            series_[size_t(next)].races[size_t(i)].locked = false;
        }
        news.newSeries = true;
    }
    // Every normal race done: the developer series open (races 1-4 each).
    if (!wasAllDone && allNormalDone()) {
        news.arcadeComplete = true;
        developerOpen_ = true;
        for (Series& d : series_) {
            if (d.kind != Kind::Developer) continue;
            for (int i = 0; i < last && i < int(d.races.size()); ++i) d.races[size_t(i)].locked = false;
        }
    }
    const bool special = std::any_of(series_.begin(), series_.end(),
                                     [](const Series& other) { return other.kind == Kind::ExtremeNitro; });
    if (extremeLast_ && special && !extremeOpen_ && allDone({Kind::Normal, Kind::Developer})) {
        openExtreme();
        news.newSeries = true;
    }
    return news;
}

bool ArcadeProgress::passed(const assets::ArcadeRace& race, const Result& result) {
    const std::string type = core::toLower(race.type);
    if (type == "circuit" || type == "p2p") return result.finished && result.place == 1;
    if (race.finishSpeed > 0.0f) return result.finished && !result.challengeFailed;  // a speed sprint
    if (type == "sprint") return result.sprintStanding == 1;
    // Show Off: the score above the target, both as whole numbers (strictly).
    if (type == "showoff") return std::trunc(result.showOffScore) > std::trunc(race.challenge);
    // The challenges: won as their results open, the lap done without a failure.
    if (type == "timedlap" || type == "perfectlap" || type == "speed")
        return result.finished && !result.challengeFailed;
    return false;
}

} // namespace game

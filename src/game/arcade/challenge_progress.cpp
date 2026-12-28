#include "game/arcade/challenge_progress.h"

#include "core/byte_reader.h"

#include <algorithm>

namespace game {

namespace {

constexpr uint32_t kVersion = 1;

void put(std::vector<uint8_t>& out, uint32_t v) {
    for (int k = 0; k < 4; ++k) out.push_back(uint8_t(v >> (8 * k)));
}

} // namespace

std::vector<uint8_t> writeChallengeSection(const std::vector<std::string>& won) {
    std::vector<uint8_t> out;
    put(out, kVersion);
    put(out, uint32_t(won.size()));
    for (const std::string& id : won) {
        put(out, uint32_t(id.size()));
        out.insert(out.end(), id.begin(), id.end());
    }
    return out;
}

std::vector<std::string> readChallengeSection(const std::vector<uint8_t>& section) {
    core::ByteReader r(section, "engstrom.dat ChallengeSeries");
    if (r.u32() != kVersion) r.fail("an unknown version");
    std::vector<std::string> won;
    for (uint32_t left = r.u32(); left > 0; --left) {
        const uint32_t size = r.u32();
        if (size > r.remaining()) r.fail("a text longer than the section");
        const std::vector<uint8_t> bytes = r.bytes(size);
        won.emplace_back(bytes.begin(), bytes.end());
    }
    return won;
}

ArcadeProgress challengeProgress(const assets::ChallengeList& list, const std::vector<std::string>& won) {
    using Kind = ArcadeProgress::Kind;
    using Opens = assets::ChallengeSeries::Opens;
    std::vector<Kind> kinds;
    for (const assets::ChallengeSeries& s : list.series) {
        kinds.push_back(list.allOpen || s.opens == Opens::InTurn ? Kind::Normal
                        : s.opens == Opens::Bonus                ? Kind::Developer
                                                                 : Kind::ExtremeNitro);
    }
    ArcadeProgress progress(list.races, list.chains(), kinds, list.ladder);
    constexpr size_t kPer = assets::ChallengeList::kPerSeries;
    for (size_t i = 0; i < list.races.races.size(); ++i) {
        if (std::find(won.begin(), won.end(), list.id(i)) != won.end()) progress.won(int(i / kPer), int(i % kPer));
    }
    return progress;
}

std::vector<std::string> challengesWon(const assets::ChallengeList& list, const ArcadeProgress& progress,
                                       const std::vector<std::string>& before) {
    std::vector<std::string> ids, won;
    constexpr size_t kPer = assets::ChallengeList::kPerSeries;
    for (size_t i = 0; i < list.races.races.size(); ++i) {
        ids.push_back(list.id(i));
        if (progress.completed(int(i / kPer), int(i % kPer))) won.push_back(ids.back());
    }
    for (const std::string& id : before) {
        if (std::find(ids.begin(), ids.end(), id) == ids.end()) won.push_back(id);
    }
    return won;
}

} // namespace game

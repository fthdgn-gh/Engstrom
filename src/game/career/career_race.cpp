#include "game/career/career_race.h"

#include "game/career/career_cars.h"
#include "game/race/car_looks.h"

#include <algorithm>

namespace game::career {

namespace {

void rgb(uint32_t argb, float out[3]) {
    out[0] = float((argb >> 16) & 0xff) / 255.0f;
    out[1] = float((argb >> 8) & 0xff) / 255.0f;
    out[2] = float(argb & 0xff) / 255.0f;
}

std::string shape(const assets::PartCatalogue& catalogue, assets::PartCategory c, int8_t index) {
    const assets::PerformancePart* p = index >= 0 ? catalogue.find(c, index) : nullptr;
    return p ? p->shape : std::string();
}

const char* typeName(const Event& e, const CareerData& data) {
    switch (EventType(e.type)) {
        case EventType::ShowOff:
            return "ShowOff";
        case EventType::PointToPoint:
            return "P2P";
        case EventType::Sprint:
            return "Sprint";
        case EventType::CrewChallenge: {
            if (e.host == 0 || e.challenge > 2) return "TimedLap";
            using T = assets::CrewChallengeFile::Type;
            switch (data.crews[e.host].challenges[e.challenge].type) {
                case T::PerfectLap:
                    return "PerfectLap";
                case T::Speed:
                    return "Speed";
                case T::Cruise:
                    return "ShowOff";
                default:
                    return "TimedLap";
            }
        }
        default:
            return "Circuit";
    }
}

} // namespace

assets::CarLook recordLook(const CarRecord& car, const CareerData& data) {
    return recordLook(car, data.parts->catalogue);
}

assets::CarLook recordLook(const CarRecord& car, const assets::PartCatalogue& catalogue) {
    assets::CarLook look;
    for (int slot = 0; slot < assets::kVisualSlots; ++slot) look.slots[size_t(slot)] = car.visual[size_t(slot)];
    look.neon = car.visual[9] >= 0;  // -1 none (the game: a fitted slot reads 0 or 1)
    rgb(car.neonColour, look.neonColour);
    rgb(car.decalColour, look.decalColour);
    look.tint = float(car.tintPercent) / 100.0f;
    look.rideHeight = car.rideHeight;
    look.dials = true;
    rgb(car.dialPanel, look.dialPanel);
    rgb(car.dialText, look.dialText);
    rgb(car.base, look.paint.base);
    rgb(car.metallic, look.paint.metallic);
    rgb(car.pearl, look.paint.pearlescent);
    look.paint.metallicShine = car.metallicShine;
    look.paint.pearlescentShine = car.pearlShine;
    look.rim = shape(catalogue, assets::PartCategory::Wheel, car.parts[size_t(assets::PartCategory::Wheel)]);
    look.exhaust = shape(catalogue, assets::PartCategory::Exhaust, car.parts[size_t(assets::PartCategory::Exhaust)]);
    look.rimColoured = car.rimColoured != 0;
    rgb(car.rimColour, look.rimColour);
    // The sponsor stickers, when on: the makers of its parts, in their colour.
    if (car.stickers != 0) {
        std::array<int, assets::kPartCategories> slots;
        for (size_t k = 0; k < slots.size(); ++k) slots[k] = car.parts[k];
        game::fitStickers(look, slots, catalogue);
        rgb(car.stickerColour, look.stickerColour);
    }
    return look;
}

bool isElimination(const Career& career, const Event& e) {
    const int oneIn = career.data().eliminations;
    const bool raced = e.type == int(EventType::Circuit) || e.type == int(EventType::PointToPoint);
    if (e.host == 0) {
        return career.data().hostEliminations && raced && !e.partsPrizeOn && e.prizePart == kHostedElimination &&
               e.race.driversPerCrew == 1;
    }
    if (oneIn <= 0 || !raced || e.hostChallenge || e.pinkSlip || e.crewChallenge || e.race.driversPerCrew > 1 ||
        career.state().player.introPending)
        return false;
    uint32_t hash = 2166136261u;  // FNV-1a
    for (const int v : {e.date.day, e.date.month, int(e.location), int(e.race.routeId)})
        hash = (hash ^ uint32_t(v)) * 16777619u;
    return (hash >> 8) % uint32_t(oneIn) == 0;
}

CareerRace careerRace(const Career& career, const Meeting& meeting, const Meeting::RaceSettings& settings,
                      const std::vector<std::string>& routes) {
    const CareerData& data = career.data();
    const CareerState& s = career.state();
    const Event& e = meeting.event();
    CareerRace r;
    RaceSpec& spec = r.spec;
    spec.career = true;
    spec.type = typeName(e, data);
    r.teamRace = meeting.driversPerCrew() > 1;
    spec.location =
        settings.routeId > 0 && size_t(settings.routeId) < routes.size() ? routes[size_t(settings.routeId)] : "";
    spec.laps = spec.type == "ShowOff" ? 9999 : settings.laps;
    if (isElimination(career, e) && meeting.grid().size() > 1) {
        spec.elimination = true;
        if (spec.type == "Circuit") spec.laps = int(meeting.grid().size()) - 1;  // a car a lap until one is left
    }
    // 1 morning, 3 evening, 4 night; anything else (2, and a 0 the race
    // start's redraw can leave) the afternoon.
    const int t = settings.timeOfDay;
    spec.time = t == 1 ? "Morning" : t == 3 ? "Evening" : t == 4 ? "Night" : "Afternoon";
    spec.weather = settings.weather == 2 ? "Wet" : "Dry";
    spec.challenge = float(settings.challengeTarget);
    // The rivals' career level: their skill offset, the throttle by a
    // quarter of it; in the intro 0.2 slower with the throttle x 0.98.
    // A watched race has no car to measure against: no offset at all.
    if (meeting.watching()) {
        spec.aiLevel = 0.0f;
    } else if (s.player.introPending) {
        spec.aiLevel = -20.0f;
        spec.aiLevelThrottle = 0.1f;
    } else {
        spec.aiLevel = s.player.rivalSkill * 100.0f;
    }

    for (size_t i = 0; i < meeting.grid().size(); ++i) {
        const Meeting::GridEntry& g = meeting.grid()[i];
        const CarRecord record = career.crewCarDressed(g.crew, g.car);
        RaceEntry entry;
        entry.car = data.cars[size_t(g.carTable)].id;
        entry.player = g.crew == 0 && g.member == 0 && meeting.playerDrives();
        entry.driver = g.crew;
        entry.driverName = g.name;
        entry.member = g.member;
        if (g.crew == 0) {
            const int mate = g.member < s.player.mateCount ? s.player.mates[size_t(g.member)] : 0;
            entry.mate = mate;
            entry.skill = entry.player ? 1.0f : s.mates[size_t(mate)].ability / 100.0f;
            entry.aggression = s.mates[size_t(mate)].recover;
        } else {
            const auto& members = data.crews[size_t(g.crew)].file.members;
            if (g.member < int(members.size())) {
                entry.skill = members[size_t(g.member)].skill / 100.0f;
                entry.aggression = members[size_t(g.member)].aggression;
            }
        }
        // A side bet's rival crew drives harder (docs/formats/career.md,
        // "Side bets"): by the stake against its own.
        const SideBet& bet = meeting.sideBet();
        // The rival who speaks: the side bet's (or pink slip's) crew leader,
        // T.K. in the intro (docs/formats/audio-banks.md, "Race speech").
        const int voiceCrew = bet.agreed ? bet.rival : s.player.introPending ? 1 : 0;
        entry.rivalVoice = voiceCrew > 0 && g.crew == voiceCrew && g.member == 0;
        if (meeting.watching()) entry.betStake = meeting.stakes()[size_t(g.crew)];
        if (bet.agreed && g.crew == bet.rival && g.crew != 0 && g.member == 0) entry.sideBetStake = int(bet.stake);
        if (bet.agreed && g.crew == bet.rival && g.crew != 0) {
            const float own = s.crews[size_t(g.crew)].sideBetStake;
            entry.skillBonus = bet.pinkSlip              ? 0.25f
                               : bet.stake < 0.75f * own ? 0.066f
                               : bet.stake > 1.25f * own ? 0.2f
                                                         : 0.125f;
        }
        // The player's crew's cars race on their own records: their wear
        // goes on; the rivals' are copies, as new.
        entry.parts = recordParts(record, g.crew == 0);
        const assets::CarLook look = recordLook(record, data);
        RaceSpecCar car;
        car.driver = entry.player ? 0 : g.crew == 0 ? -1 : g.crew;
        car.car = entry.car;
        spec.cars.push_back(car);
        if (entry.player) r.playerBodyDamage = bodyDamage(record);
        r.entries.push_back(entry);
        r.looks.push_back(look);
        r.gridIndex.push_back(int(i));
    }
    markBodyKit(r.entries, r.looks);  // the custom spoilers' and bumpers' downforce
    return r;
}

CareerRace testDriveRace(const Career& career, int garageIndex) {
    const CareerData& data = career.data();
    const CareerState& s = career.state();
    CareerRace r;
    if (garageIndex < 0 || size_t(garageIndex) >= s.garage.size()) return r;
    const CarRecord& record = s.garage[size_t(garageIndex)];
    RaceSpec& spec = r.spec;
    spec.career = true;
    spec.type = "TestDrive";
    spec.location = "Speedway_R1";
    spec.laps = 99999;
    spec.time = "Morning";
    spec.weather = "Dry";
    RaceEntry entry;
    entry.car = data.cars[size_t(recordCar(record, data))].id;
    entry.player = true;
    entry.skill = 1.0f;
    entry.parts = recordParts(record, true);
    RaceSpecCar car;
    car.car = entry.car;
    spec.cars.push_back(car);
    r.entries.push_back(entry);
    r.looks.push_back(recordLook(record, data));
    r.gridIndex.push_back(0);
    markBodyKit(r.entries, r.looks);  // the custom spoilers' and bumpers' downforce
    return r;
}

} // namespace game::career

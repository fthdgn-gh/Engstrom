#include "game/career/career_race.h"

#include "game/career/career_cars.h"
#include "game/race/car_looks.h"

#include <algorithm>
#include <cmath>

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

namespace {

// One the player hosts, marked `kind` in its parts prize's number.
bool hostedAs(const Event& e, int32_t kind) {
    return e.host == 0 && !e.partsPrizeOn && e.prizePart == kind && e.race.driversPerCrew == 1;
}

bool circuitOrPointToPoint(const Event& e) {
    return e.type == int(EventType::Circuit) || e.type == int(EventType::PointToPoint);
}

// A rival crew's own race that a mod may run its way.
bool canBeOther(const Career& career, const Event& e) {
    return e.host != 0 && circuitOrPointToPoint(e) && !e.hostChallenge && !e.pinkSlip && !e.crewChallenge &&
           e.race.driversPerCrew <= 1 && !career.state().player.introPending;
}

uint32_t eventHash(const Event& e) {
    uint32_t hash = 2166136261u;  // FNV-1a
    for (const int v : {e.date.day, e.date.month, int(e.location), int(e.race.routeId)})
        hash = (hash ^ uint32_t(v)) * 16777619u;
    return hash;
}

} // namespace

bool isElimination(const Career& career, const Event& e) {
    if (e.host == 0)
        return career.data().hostEliminations && circuitOrPointToPoint(e) && hostedAs(e, kHostedElimination);
    const int oneIn = career.data().eliminations;
    return oneIn > 0 && canBeOther(career, e) && (eventHash(e) >> 8) % uint32_t(oneIn) == 0;
}

bool isChampionship(const Career& career, const Event& e) {
    const ChampionshipSettings& c = career.data().championships;
    if (e.host == 0) {
        const int races = (e.prizePart & 0xff) - kHostedChampionship;
        return c.hosting && circuitOrPointToPoint(e) && races >= 2 && races <= 6 && hostedAs(e, e.prizePart);
    }
    // (Other bits than an elimination's: the two are drawn apart.)
    return c.career > 0 && canBeOther(career, e) && !isElimination(career, e) &&
           (eventHash(e) >> 16) % uint32_t(c.career) == 0;
}

int championshipRaces(const Career& career, const Event& e) {
    if (!isChampionship(career, e)) return 1;
    if (e.host == 0) return (e.prizePart & 0xff) - kHostedChampionship;
    const std::vector<int>& races = career.data().championships.races;
    return races[size_t(eventHash(e) >> 24) % races.size()];
}

int prizeOf(const Career& career, const Event& e, int place) {
    const CareerData& d = career.data();
    const int races = championshipRaces(career, e);
    const float share = races > 1 ? d.championships.prize * float(races) : 1.0f;
    return d.options.prize(int(std::lround(float(e.race.prizes[size_t(place)]) * share)));
}

void setHostedRoutes(Event& e, const std::vector<int>& ids) {
    // Seven bits each, from bit 8: three in the prize's category, two in its part.
    for (size_t i = 0; i < ids.size() && i < 5; ++i) {
        int32_t& field = i < 3 ? e.prizeCategory : e.prizePart;
        const int shift = 8 + 7 * int(i % 3);
        const int id = ids[i] > 0 && ids[i] < 128 ? ids[i] : 0;
        field = (field & ~(127 << shift)) | (id << shift);
    }
}

int hostedRoute(const Event& e, int race) {
    if (race < 1 || race > 5) return 0;
    return ((race <= 3 ? e.prizeCategory : e.prizePart) >> (8 + 7 * ((race - 1) % 3))) & 127;
}

void setHostedLaps(Event& e, const std::vector<int>& indices) {
    // Four bits each (0: none): two in the category's low byte, two from bit 22 of the part.
    for (size_t i = 0; i < indices.size() && i < 4; ++i) {
        int32_t& field = i < 2 ? e.prizeCategory : e.prizePart;
        const int shift = (i < 2 ? 0 : 22) + 4 * int(i % 2);
        const int kept = indices[i] >= 0 && indices[i] < 15 ? indices[i] + 1 : 0;
        field = (field & ~(15 << shift)) | (kept << shift);
    }
}

int hostedLaps(const Event& e, int race) {
    if (race < 1 || race > 4) return -1;
    const int i = race - 1;
    return (((i < 2 ? e.prizeCategory : e.prizePart) >> ((i < 2 ? 0 : 22) + 4 * (i % 2))) & 15) - 1;
}

std::vector<int> championshipRouteIds(const Career& career, const Event& e, const std::vector<std::string>& routes) {
    const CrewData& district = career.data().crews[size_t(e.host != 0 ? e.host : e.location)];
    const auto name = [&](int id) { return id > 0 && size_t(id) < routes.size() ? routes[size_t(id)] : std::string(); };
    std::vector<std::string> pool;
    for (const auto* list : {&district.circuits, &district.p2p}) {
        for (const RouteRef& r : *list) {
            const std::string world = name(r.id);
            if (!world.empty() && std::find(pool.begin(), pool.end(), world) == pool.end()) pool.push_back(world);
        }
    }
    std::vector<int> ids;
    for (const std::string& world :
         championshipRoutes(name(e.race.routeId), pool, championshipRaces(career, e), eventHash(e))) {
        const int chosen = e.host == 0 ? hostedRoute(e, int(ids.size())) : 0;
        ids.push_back(!name(chosen).empty() ? chosen
                                            : int(std::find(routes.begin(), routes.end(), world) - routes.begin()));
    }
    return ids;
}

Championship careerChampionship(const Career& career, const Event& e, const std::vector<std::string>& routes) {
    std::vector<std::string> worlds;
    for (const int id : championshipRouteIds(career, e, routes)) worlds.push_back(routes[size_t(id)]);
    // The player's own meet has the laps they chose for each race; a crew's about half of
    // the event's in each race, so that all of them are not too long.
    const bool circuit = e.type == int(EventType::Circuit);
    const int laps = e.host == 0 && circuit ? std::max<int>(1, e.race.laps)
                     : !circuit             ? 2
                                            : std::max(2, (e.race.laps + 1) / 2);
    std::vector<int> each(std::max<size_t>(worlds.size(), 1), laps);
    const auto& choices = career.data().hostLaps;
    for (size_t i = 1; e.host == 0 && i < each.size(); ++i) {
        const int at = hostedLaps(e, int(i));
        if (at >= 0 && at < int(choices.size())) each[i] = choices[size_t(at)];
    }
    return Championship(worlds, each, career.data().championships.points);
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

#pragma once

// What a career holds (docs/formats/career.md, "What a career holds"): the
// clock and the events, the player, the garage, the crews and crew mates,
// the phone, the dealer's stock, the history graphs. Plain data, the part
// a save keeps (CMSGlobal.sav, docs/formats/saves.md); the rules that change
// it are game::career::Career's. Fields whose use is not known yet are kept
// as they are read so that a save written back is the same.

#include "assets/career/career_files.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace game::career {

inline constexpr int kCrews = assets::kCareerCrews;  // 0 the player's
inline constexpr int kMates = assets::kCrewMates;    // 0 the player
inline constexpr int kEvents = 30;
inline constexpr int kGarageSize = 55;
// The game's car table, 0 = NONE (config/car-table.toml). Cars added by
// the modding tools follow it in CareerData::cars (docs/formats/career.md,
// "Added cars"); the save's tables keep this many.
inline constexpr int kCarTable = 53;
// J1CustomCars' added cars: numbered 53 .. 53 + 73.
inline constexpr int kToolCarSlots = 74;
inline constexpr int kStockSlots = 159;
inline constexpr int kContacts = 26;
inline constexpr int kHistorySamples = 50;
inline constexpr int kSlots = 10;  // visual slots, and performance categories

// A day: day of the month (0-based) and a month counter (month of the year
// = month % 12).
struct Date {
    int day = 0, month = 0;
    bool operator==(const Date& o) const { return day == o.day && month == o.month; }
    bool operator!=(const Date& o) const { return !(*this == o); }
    bool before(const Date& o) const { return month != o.month ? month < o.month : day < o.day; }
};
int daysInMonth(int month);
// `d` moved on by `days` (>= 0), carrying into the next months.
Date addDays(Date d, int days);

enum class EventType : int32_t { CrewChallenge = 0, ShowOff = 2, PointToPoint = 3, Circuit = 4, Sprint = 5 };

// An event's race ("The race of an event").
struct EventRace {
    uint8_t used = 0;        // 1 once made
    uint8_t unknown1 = 0;    // 0
    uint8_t partsPrize = 0;  // 1 with a parts prize
    int32_t type = 0;        // EventType
    int32_t teamRace = 0;    // more than one driver per crew
    uint8_t maxCrews = 0;
    std::array<uint8_t, kCrews> crews{};  // racing
    uint8_t crewCount = 0;
    uint8_t driversPerCrew = 0;
    uint8_t cars = 0;        // all drivers
    int32_t routeId = 0;     // a slot of config/record-routes.toml
    int32_t routeIndex = 0;  // in the host's list of that type
    uint8_t laps = 0;        // 127 for a Show Off
    float km = 0;
    std::array<int32_t, 3> prizes{};
};

struct Event {
    uint8_t used = 0, closed = 0;
    uint8_t hostChallenge = 0, pinkSlip = 0, prototype = 0, crewChallenge = 0;
    uint8_t challenge = 0xff;  // which crew challenge (0xff none)
    Date date;
    uint8_t host = 0;      // 1..8, 0 the player's own
    uint8_t location = 0;  // the crew whose district it is in
    int32_t type = 0;      // EventType
    int32_t fee = 0, purse = 0;
    EventRace race;
    uint8_t racesMade = 0;    // 1
    uint8_t currentRace = 0;  // 0
    std::array<uint8_t, kCrews> attending{};
    int32_t country = 0, make = 0, model = 0;  // criteria; 0 = any (country / make indices, car table index)
    int32_t carClass = 8;                      // 0..7, 8 any
    int32_t partsPrizeOn = 0, prizeCategory = 0, prizePart = 0;
    int32_t timeOfDay = 0, weather = 0;  // 1..4, 1..2

    bool open() const { return used && !closed; }
    std::array<uint8_t, 0x84> raw{};  // as read: the bytes no field covers
};

struct Clock {
    Date today;
    int32_t dayCount = 0;   // days since the career began
    int32_t monthCopy = 0;  // the month again (reader not known)
};

// A garage car: the game's car record, its fields as the save holds them.
// Colours are 0xAARRGGBB.
struct CarRecord {
    std::array<char, 64> name{};  // "<ID>_STOCK", whole buffer
    uint32_t base = 0xff8b8b8b, metallic = 0xffc3c3c3, pearl = 0xff8b8b8b;
    float metallicShine = 0.5f, pearlShine = 0.1f;
    uint32_t neonColour = 0xffff0000, dialPanel = 0xc82627c2, dialText = 0xffb6b6fd;
    uint32_t decalColour = 0xff808080, stickerColour = 0xffffffff, rimColour = 0xff808080;
    uint32_t rimColoured = 0;
    std::array<int8_t, kSlots> visual{-1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
    std::array<int8_t, kSlots> parts{-1, -1, -1, -1, -1, -1, -1, -1, -1, -1};  // by assets::PartCategory
    float rideHeight = 0;
    float gearSlider = 0.5f;
    int16_t tintPercent = 0;              // window tint x 100
    std::array<int16_t, 8> raceCounts{};  // races and wins by kind
    float invested = 0, won = 0;
    uint32_t horn = 1;  // carhorn1..6
    uint32_t unknown50 = 0, unknown54 = 0;
    float brakeWear = 0;
    uint32_t unknown80 = 0;
    float tyreWear = 0;
    uint32_t unknown78 = 0;
    float nitroTank = 0;
    float bhp = 0;
    // The dynamometer's last run: its top torque, power and speed, in the
    // units shown then (-1: none yet).
    float dynoTorque = -1.0f, dynoPower = -1.0f, dynoSpeed = -1.0f;
    bool hasDamageGrid = false;         // the damage grid is kept (every car the game makes has one)
    std::array<uint8_t, 256> damage{};  // per cell, 0..255 (docs/formats/damage.md)
    float chip = 1.0f;
    // The failures latched in a race (docs/formats/damage.md, "What fails").
    uint32_t steeringDamaged = 0, turboBlown = 0, neonDamaged = 0, nitroLeak = 0;
    uint32_t stickers = 1;
    // J1CustomCars' gearbox variants (not in CMSGlobal.sav; its
    // J1CustomCarsGearbox.sav): the fitted one (0 the car's own) and those
    // bought (bit n - 1 for variant n).
    uint8_t gearboxFitted = 0, gearboxOwned = 0;

    std::string id() const;  // name without "_STOCK"
};

// One of the dealer's stock cars ("The car dealer").
struct StockCar {
    int32_t slot = 0, car = 0;  // its place; car table index
    int32_t used = 0;           // 0 new, 1 used
    int32_t condition = 0;      // 0 Excellent, 1 Good, 2 Poor
    int32_t drive = 0;          // 0 FWD, 1 RWD, 2 4WD
    int32_t mileage = 0, bhp = 0, price = 0;
    int32_t randomise = 0;      // 0 always: buying would randomise its parts
    int32_t damagePattern = 0;  // 1..3 for a Poor car
    int32_t best = 0;           // 0 always
    uint32_t base = 0, metallic = 0, pearl = 0;
    float metallicShine = 0, pearlShine = 0;
};

struct Dealer {
    std::array<std::array<uint8_t, 0x40>, kStockSlots> raw{};  // as read
    std::vector<StockCar> stock;                               // the first `count`
    int32_t topTier = 0;                                       // highest tier offered
};

struct Phone {
    std::array<uint8_t, kContacts * 0x48> contactsRaw{};  // contacts past the count are leftovers
    int32_t contactCount = 0;
    int32_t model = 0;  // 0..5
    int32_t hostRightsExplained = 0;
};

// Each crew's state ("What a career holds").
struct CrewState {
    std::array<float, assets::kRespectCategories> pending{};  // respect still to apply
    int32_t respect = 0;
    std::array<int32_t, 4> rights{};                      // ATTEND, RACE, PINK SLIP, HOST
    float collectionReference = 0, bestCarReference = 0;  // floats in the save
    float showOffTarget = 1000.0f;
    // The player's crew only: its drivers' names and short names.
    std::array<std::array<char, 25>, 4> names{}, shortNames{};
    int32_t hostOffered = 0, hostWon = 0, hostLost = 0;
    int32_t pinkSlipCounter = 0;
    std::array<int32_t, assets::kCrewChallenges> challengeWon{};
    int32_t contactDamage = 0;
    int32_t winsAtHost = 0;
    int32_t unknown2d4 = 0, unknown2d8 = 0;
    float sideBetStake = 0;
    int32_t wonLastSideBet = -1;
    int32_t pinkSlips = 0;
};

struct MateState {
    int32_t joinCrew = 0;
    float ability = 0, abilityLimit = 100, recover = 0, recoverLimit = 100, learnRate = 0, forgetRate = 0;
    int32_t joined = 0, races = 0, wins = 0;
    int32_t joinedMonth = 0;
    int32_t daysSinceRace = 0;
    int32_t joinCounter = 100;
    int32_t slot = 0;  // in the player's crew
};

struct PlayerState {
    int32_t money = 40000;
    std::array<uint8_t, 16> unusedPointers{};  // kept as read
    int32_t mateCount = 0;
    std::array<int32_t, kMates> mates{};  // mate index per slot (for slots < mateCount)
    int32_t lastHostedMeet = 7;
    int32_t unknown624 = -1;
    int32_t betPrizes = 0, winnings = 0;
    int16_t racesJudged = 0;
    std::array<int16_t, 7> winsByType{};
    std::array<int16_t, kCrews> winsByLocation{};
    std::array<int16_t, kCrews> crewBehind{};
    int16_t unknown4a = 0;
    int16_t racesLost = 0;
    // Per car of the car table ("Unlocks"), added cars after the game's
    // (CMSGlobal.sav keeps kCarTable; Career sizes them to its cars).
    std::vector<std::array<int8_t, kSlots>> partUnlocks = std::vector<std::array<int8_t, kSlots>>(kCarTable),
                                            visualUnlocks = std::vector<std::array<int8_t, kSlots>>(kCarTable);
    std::vector<int8_t> paintUnlock = std::vector<int8_t>(kCarTable);
    std::vector<uint8_t> unlockPlace = std::vector<uint8_t>(kCarTable);
    int32_t introPending = 0;
    int32_t completed = 0;
    int32_t carSpending = 0, carWinnings = 0, garageSellValue = 0;
    int32_t collectionCheck = 0, unknown4f8 = 0, bestCarCheck = 0;
    float rivalSkill = -0.4f;
};

struct History {
    std::array<std::array<float, kHistorySamples>, kCrews> series{};  // 0 money, 1..8 the rivals' respect
    int32_t next = 0;
};

struct CareerState {
    int32_t introDone = 0;  // the save's first value: the intro ended (CAREER then offers CONTINUE)
    Clock clock;
    std::array<Event, kEvents> events;
    int32_t hostDateDay = 0, hostDateMonth = 0;  // the date picked for an event the player hosts
    PlayerState player;
    std::vector<CarRecord> garage;
    uint32_t garageTail = 0;
    std::vector<uint8_t> fillerRaw;  // the save's filler cars after the garage (read and dropped by the game)
    Phone phone;
    Dealer dealer;
    std::array<uint8_t, 58> adviceRaw{};  // the advice state (not decoded here)
    History history;
    std::array<CrewState, kCrews> crews;
    std::array<MateState, kMates> mates;
};

} // namespace game::career

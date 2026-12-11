#pragma once

// The LAN session's messages, built and read byte by byte
// (docs/formats/network.md, "The session"). Pure data: what a car block means
// for a car, or a car state for a vehicle, is the game side's business.
// Readers accept a message at least as long as its layout (the game checks
// none) and refuse a shorter one; unused bytes are written as zeros.

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace net::lan {

namespace msg {
constexpr uint8_t kInfoRequest = 0x00;
constexpr uint8_t kPlayerInfo = 0x01;
constexpr uint8_t kCar = 0x02;
constexpr uint8_t kDistrict = 0x03;
constexpr uint8_t kRoute = 0x04;
constexpr uint8_t kLaps = 0x05;
constexpr uint8_t kTimeOfDay = 0x06;
constexpr uint8_t kWeather = 0x07;
constexpr uint8_t kCarGroup = 0x08;  // (the game's code names it the race type; on LAN, the car group)
constexpr uint8_t kTimeLimit = 0x09;
constexpr uint8_t kSessionState = 0x0a;
constexpr uint8_t kCarChoice = 0x0b;
constexpr uint8_t kRoster = 0x0e;
constexpr uint8_t kLoaded = 0x0f;
constexpr uint8_t kStartClock = 0x10;
constexpr uint8_t kClockRequest = 0x11;
constexpr uint8_t kClockAnswer = 0x12;
constexpr uint8_t kFinished = 0x13;
constexpr uint8_t kCarState = 0x14;
constexpr uint8_t kLooseParts = 0x15;
constexpr uint8_t kPlace = 0x17;
constexpr uint8_t kLeader = 0x18;
constexpr uint8_t kShowOffScore = 0x19;
constexpr uint8_t kShowOffMove = 0x1a;
constexpr uint8_t kPoints = 0x1b;
} // namespace msg

constexpr int kMostNameChars = 26;
constexpr int kRosterSlots = 6;

// A car as another machine needs it (0x74 bytes); defaults as the game's.
struct CarBlock {
    std::string carId;                    // as in cardefs, without "_STOCK"; at most 23 characters
    std::array<uint8_t, 10> visual;       // 0xff none
    std::array<uint8_t, 10> performance;  // 0xff stock
    uint32_t neon = 0xffffffff;
    uint32_t paintBase = 0xffffffff, paintMetallic = 0xffffffff, paintPearl = 0xffffffff;
    uint32_t decal = 0xffffffff;
    uint32_t stickers = 0xff000000;
    uint32_t stickersOn = 1;
    float metallicShine = 0.5f, pearlShine = 0.25f;
    uint32_t dial1 = 0xc82627c2, dial2 = 0xc8a9f0ff;
    uint32_t rim = 0xffffffff, rimChosen = 0;
    float tint = 0, rideHeight = 0, gears = 0.5f, chip = 1.0f;
    uint32_t horn = 1;

    CarBlock() {
        visual.fill(0xff);
        performance.fill(0xff);
    }
};

// A player's values, as player info carries them.
struct PlayerValues {
    uint32_t notRacing = 1, ready = 0;
    int32_t gridSlot = 0, raceDistance = 0;
    uint32_t finished = 0;
    float raceTime = 0, bestLap = 0;
    int32_t place = 0;
    uint32_t gone = 0;
    int32_t points = 0, races = 0, showOffScore = 0;
    uint32_t timedOut = 0;
};

struct PlayerInfo {
    uint32_t index = 0;
    std::string name;  // one byte per character
    PlayerValues values;
    // Online: the player's GameSpy profile id (0 none, as on a LAN).
    uint32_t profile = 0;
};

// What the host sets up.
struct RaceSettings {
    std::string district, route;  // keys, at most 31 characters
    int32_t laps = 0, timeOfDay = 0, weather = 0, carGroup = 0, timeLimit = 0;
};

struct SessionState {
    int32_t stage = 0;
    uint32_t sequence = 0;
    RaceSettings settings;
};

struct RosterPlayer {
    int32_t machine = 0;  // as the receiver knows it: -1 itself, 0 the host
    uint32_t index = 0;
    std::string name;
    CarBlock car;
    uint32_t gone = 0;
    float raceTime = 0, bestLap = 0;
    int32_t gridSlot = 0;
};

struct Roster {
    RaceSettings settings;
    bool watchOnly = false;
    std::vector<RosterPlayer> players;  // at most 6
};

// A car's state (0x40 bytes); floats as the car keeps them, quantised on the
// way (docs/formats/network.md, "The car state").
struct CarState {
    std::array<float, 3> position{}, velocity{}, angularVelocity{};
    std::array<float, 4> orientation{0, 0, 0, 1};
    std::array<float, 4> wheelSpin{};
    float throttle = 0, brake = 0, handbrake = 0, steering = 0;
    float engine = 0;  // rad/s
    float raceDistance = 0;
    int gear = 0;  // 0..7
    bool clutch = false, putBack = false, paused = false, horn = false, nitro = false;
};

struct CarStateMessage {
    uint32_t index = 0;
    float clock = 0;  // the sender's race clock
    CarState state;
};

struct Finished {
    uint32_t index = 0;
    float raceTime = 0, bestLap = 0;
};

// The many small ones: {id, [4] index or value, [8] value}.
std::vector<uint8_t> withValue(uint8_t id, uint32_t value);                  // 8 bytes: 0x00, 0x05..0x09
std::vector<uint8_t> withPair(uint8_t id, uint32_t first, uint32_t second);  // 12 bytes: 0x15, 0x17..0x1b
std::vector<uint8_t> withKey(uint8_t id, const std::string& key);            // 0x21 bytes: 0x03, 0x04
std::optional<uint32_t> readValue(const std::vector<uint8_t>& m);            // [4]
std::optional<std::pair<uint32_t, uint32_t>> readPair(const std::vector<uint8_t>& m);
std::optional<std::string> readKey(const std::vector<uint8_t>& m);

std::vector<uint8_t> playerInfo(const PlayerInfo& p);
std::vector<uint8_t> car(uint32_t index, const CarBlock& c);
std::vector<uint8_t> carChoice(uint32_t index, bool ready, const CarBlock& c);
std::vector<uint8_t> sessionState(const SessionState& s);
std::vector<uint8_t> roster(const Roster& r);
std::vector<uint8_t> carState(const CarStateMessage& m);
std::vector<uint8_t> finished(const Finished& f);
std::vector<uint8_t> clockRequest(float askerClock);
std::vector<uint8_t> clockAnswer(float askerClock, float hostClock);

std::optional<PlayerInfo> readPlayerInfo(const std::vector<uint8_t>& m);
std::optional<std::pair<uint32_t, CarBlock>> readCar(const std::vector<uint8_t>& m);
struct CarChoice {
    uint32_t index = 0;
    bool ready = false;
    CarBlock car;
};
std::optional<CarChoice> readCarChoice(const std::vector<uint8_t>& m);
std::optional<SessionState> readSessionState(const std::vector<uint8_t>& m);
std::optional<Roster> readRoster(const std::vector<uint8_t>& m);
std::optional<CarStateMessage> readCarState(const std::vector<uint8_t>& m);
std::optional<Finished> readFinished(const std::vector<uint8_t>& m);
std::optional<float> readClockRequest(const std::vector<uint8_t>& m);
std::optional<std::pair<float, float>> readClockAnswer(const std::vector<uint8_t>& m);

// The 0x74-byte block alone (inside 0x02, 0x0b and the roster).
void putCarBlock(std::vector<uint8_t>& out, size_t at, const CarBlock& c);
CarBlock getCarBlock(const uint8_t* at);

} // namespace net::lan

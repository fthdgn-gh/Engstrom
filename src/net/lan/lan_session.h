#pragma once

// The LAN game's session (docs/formats/network.md, "The session"): the
// players of every machine, the host's race set-up and the stages from the
// lobby to the launch. It sits on the transport and speaks the game's own
// messages, so it plays with the original. It knows nothing of menus or cars:
// the front end calls in what its players do and reads the players, the
// set-up and the events back.
//
// Runs on the caller's thread: update() once a frame with the real time
// passed. Its timers run on that time, not on frames.

#include "net/lan/lan_transport.h"
#include "net/lan/session_messages.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace net::lan {

// The session's stages, announced by the host (0x0a).
namespace stage {
constexpr int kLobby = 0;
constexpr int kRaceType = 1;
// 2 to 7: the host on one of the set-up pages; which page is which stage is
// the front end's business (the document's "Stages").
constexpr int kFirstSetUp = 2;
constexpr int kLastSetUp = 7;
constexpr int kCarChoice = 8;
constexpr int kLoading = 9;
constexpr int kLoaded = 10;
constexpr int kStartClock = 11;
constexpr int kRace = 12;
} // namespace stage

// A player of the session; `machine` as this machine knows it:
// LanTransport::kThisMachine for its own, kHost for the host's.
struct SessionPlayer {
    uint32_t machine = 0;
    uint32_t index = 0;
    bool known = false;  // its player info (0x01) has come
    std::string name;
    CarBlock car;
    PlayerValues values;
    bool mine() const { return machine == LanTransport::kThisMachine; }
};

// One of this machine's players, as it enters the session.
struct LocalPlayer {
    std::string name;
    CarBlock car;
};

struct SessionEvent {
    enum class Kind {
        Joined,            // we are in the host's game
        Refused,           // the host's game is full
        JoinTimedOut,      // the host did not answer
        Ended,             // the host left (`timedOut`): the session is over
        PlayerJoined,      // a player of another machine (`machine`, `index`)
        PlayerLeft,        // removed, or marked gone during a race
        PlayerKnown,       // its name and values came
        CarChanged,        // its car block
        ReadyChanged,      // its ready
        SetUpChanged,      // the host's set-up
        StageChanged,      // stage()
        CountdownChanged,  // countdownRunning()
        Launched,          // the racers and the grid are set (stage 9); watchOnly() says whether we race
    };
    Kind kind = Kind::StageChanged;
    uint32_t machine = 0;
    uint32_t index = 0;
    bool timedOut = false;
};

class LanSession {
public:
    static constexpr float kAskEvery = 2.0f;      // 0x00, and 0x0b at the car choice
    static constexpr float kLaunchAfter = 30.0f;  // from a host player's ready

    struct Hooks {
        // 32 random bits: the grid's shuffle.
        std::function<uint32_t()> random;
    };

    // The session drives `transport` (its update and events); the transport
    // stays the caller's, for the search.
    LanSession(LanTransport& transport, Hooks hooks);

    // Hosting a game named `name`, or joining `game`, with this machine's
    // players (1 or 2).
    void host(std::u16string name, std::vector<LocalPlayer> players, int most = kMostPlayers);
    void join(const FoundGame& game, std::vector<LocalPlayer> players);
    void leave();

    // Time passes: the transport, the messages, the session's timers.
    void update(float seconds);
    std::vector<SessionEvent> takeEvents();

    bool hosting() const { return transport_.hosting(); }
    bool inSession() const { return transport_.inGame(); }
    int stage() const { return stage_; }
    const RaceSettings& setUp() const { return settings_; }
    const std::vector<SessionPlayer>& players() const { return players_; }
    const SessionPlayer* player(uint32_t machine, uint32_t index) const;
    // The 30 s launch count: running, and its seconds left.
    bool countdownRunning() const { return countdown_; }
    float countdownLeft() const;
    // From the roster: this machine only watches the race.
    bool watchOnly() const { return watchOnly_; }

    // This machine's players (`index` 0 first).
    void chooseCar(uint32_t index, const CarBlock& car);  // 0x02 to all
    void setReady(uint32_t index, bool ready);            // 0x0b to all

    // The host's set-up, sent to all as it changes.
    void setDistrict(const std::string& key);
    void setRoute(const std::string& key);
    void setLaps(int32_t laps);
    void setTimeOfDay(int32_t value);
    void setWeather(int32_t value);
    void setRaceType(int32_t value);
    void setTimeLimit(int32_t minutes);
    // The host moves the session on (0x0a to all). Stage 9 is the launch,
    // which the session makes itself.
    void setStage(int stage);

private:
    SessionPlayer* find(uint32_t machine, uint32_t index);
    void emit(SessionEvent::Kind kind, uint32_t machine = 0, uint32_t index = 0, bool timedOut = false);
    void addLocals();
    void onTransport(const LanEvent& e);
    void onMessage(uint32_t from, const std::vector<uint8_t>& m);
    void onPlayerInfo(uint32_t from, const PlayerInfo& info);
    void onSessionState(const SessionState& s);
    void onCarChoice(uint32_t from, const CarChoice& c);
    void onRoster(const Roster& r);
    void onMachineLeft(uint32_t machine, bool timedOut);
    void endSession();
    void resetForStage();  // every stage change: not racing, values cleared
    void retry();          // every 2 s: 0x00 for the unknown, 0x0b at the car choice
    void hostUpdate(float seconds);
    void launch();
    std::vector<uint8_t> rosterFor(uint32_t machine, bool watchOnly) const;
    std::vector<uint8_t> stateMessage() const;
    void setCountdown(bool on);
    void sendSetting(std::vector<uint8_t> m);

    LanTransport& transport_;
    Hooks hooks_;
    std::vector<LocalPlayer> locals_;
    std::vector<SessionPlayer> players_;
    std::vector<SessionEvent> events_;
    RaceSettings settings_;
    int stage_ = stage::kLobby;
    uint32_t sequence_ = 0;
    bool watchOnly_ = false;
    bool countdown_ = false;
    float countdownTime_ = 0;
    float retryTimer_ = 0;
};

} // namespace net::lan

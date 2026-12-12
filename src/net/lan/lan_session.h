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
#include "net/lan/remote_car.h"
#include "net/lan/session_messages.h"

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace net::lan {

// The session's stages, announced by the host (0x0a).
namespace stage {
constexpr int kLobby = 0;
constexpr int kCarGroup = 1;  // the host chooses the car group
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
    uint32_t profile = 0;  // online: its GameSpy profile id
    CarBlock car;
    PlayerValues values;
    // In the race: another machine's car as its states (0x14) move it; this
    // machine's car as the race last told the session.
    RemoteCar remote;
    CarState state;
    bool hasState = false;
    uint8_t looseParts = 0;  // body parts come off (0x15)
    float sendTimer = 0;
    bool mine() const { return machine == LanTransport::kThisMachine; }
};

// One of this machine's players, as it enters the session.
struct LocalPlayer {
    std::string name;
    CarBlock car;
    uint32_t profile = 0;  // online: its GameSpy profile id
};

// A race as it ended (the online stats': docs/formats/online.md).
struct RaceOutcome {
    struct Racer {
        bool mine = false;
        uint32_t profile = 0;
        bool gone = false, finished = false;
    };
    std::vector<Racer> places;  // in place order
    bool anyFinished = false;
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
        Finished,          // a player finished (`value` 1 for the race's first finisher)
        PlaceChanged,      // one of this machine's players' place (`value`)
        Leader,            // show "NEW LEADER: name" (`value` 1) or "1st: name" (0) for the player
        RaceEndsIn,        // show "Race ends in `value` seconds"
        PutBack,           // the player's car is put back on the track (its state said so)
        LooseParts,        // the player's car lost body parts (`value`: the bits)
        ShowOffScore,      // its Show Off score (`value`)
        ShowOffMove,       // its special move (`value`)
        PointsChanged,     // its lobby points
        RaceEnded,         // the race is over (raceOutcome())
    };
    Kind kind = Kind::StageChanged;
    uint32_t machine = 0;
    uint32_t index = 0;
    bool timedOut = false;
    int32_t value = 0;
};

// What the race type asks of the session; the front end knows the type.
struct RaceRules {
    bool placePoints = true;    // 10/6/4/3/1 by place at the race's end
    bool leaderNotices = true;  // the leader's notices
};

// An online career game's rules (docs/formats/front-end.md, "Online
// career"): the drivers per crew, the pink slip. Its race type comes as the
// car group's message (0x08): careerRaceType().
struct CareerRules {
    bool on = false;
    int team = 1;
    bool pinkSlip = false;
    // The cars it takes: the class range (indices, 0 the strongest) and the
    // criterion (type 0 none, 1 territory, 2 make, 3 model).
    int lower = 7, upper = 0;
    int criteriaType = 0, criteria = 0;
};
enum class CareerRaceType { Circuit, Sprint, ShowOff };
CareerRaceType careerRaceType(int32_t value);

class LanSession {
public:
    static constexpr int kSprintRacers = 4;  // a career Sprint's racers at most
    static constexpr int kPinkSlipPlayers = 2;
    static constexpr float kAskEvery = 2.0f;      // 0x00, and 0x0b at the car choice
    static constexpr float kLaunchAfter = 30.0f;  // from a host player's ready
    static constexpr float kLoadingWait = 60.0f;  // for the machines' 0x0f
    static constexpr float kStartClock = 3.0f;
    static constexpr float kClockAskEvery = 0.4f;
    static constexpr float kRaceEnds = 63.0f;     // from the first finish
    static constexpr float kAllDoneWait = 10.0f;  // after every racer finished or gone
    static constexpr float kPlacesEvery = 1.0f;
    static constexpr float kLeaderEvery = 20.0f;
    static constexpr float kLeaderAfter = 10.0f;  // no new-leader notice before
    static constexpr float kLoosePartsEvery = 5.0f;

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
    // Joining a game whose join the matchmaking has started (online).
    void joinStarted(std::vector<LocalPlayer> players);
    void leave();
    // Leaving because the network is lost (the race's "A network error has
    // occurred."): as leave(), and remembered (leftLost) till the next
    // host or join.
    void leaveLost();
    bool leftLost() const { return leftLost_; }
    // Sending has failed for 3 s (LanTransport::networkLost).
    bool networkLost() const { return transport_.networkLost(); }

    // Time passes: the transport, the messages, the session's timers.
    void update(float seconds);
    std::vector<SessionEvent> takeEvents();

    bool hosting() const { return transport_.hosting(); }
    bool inSession() const { return transport_.inGame(); }
    int stage() const { return stage_; }
    const RaceSettings& setUp() const { return settings_; }
    const std::vector<SessionPlayer>& players() const { return players_; }
    const SessionPlayer* player(uint32_t machine, uint32_t index) const;
    // The count of the stage: 30 s to the launch (8), 60 s for the loading
    // (10), 63 s to the race's end (12): running, and its seconds left.
    bool countdownRunning() const { return countdown_; }
    float countdownLeft() const;
    // The start clock (stage 11) and the race clock (12), in seconds.
    float startClock() const { return startClock_; }
    float raceClock() const { return raceClock_; }
    // The racers in place order, as last sorted (once a second).
    std::vector<const SessionPlayer*> order() const;
    // From the roster: this machine only watches the race.
    bool watchOnly() const { return watchOnly_; }
    // The race last ended (RaceEnded).
    const RaceOutcome& raceOutcome() const { return outcome_; }

    // This machine's players (`index` 0 first).
    void chooseCar(uint32_t index, const CarBlock& car);  // 0x02 to all
    void setReady(uint32_t index, bool ready);            // 0x0b to all

    // The race: its first frame (loading done, 0x0f to the host); every step,
    // each of this machine's cars; a finish; the Show Off's own messages.
    void setRules(const RaceRules& rules) { rules_ = rules; }
    // An online career game's (set on hosting and joining; off for any
    // other game).
    void setCareer(const CareerRules& rules) { career_ = rules; }
    const CareerRules& career() const { return career_; }
    void raceBegins();
    void setCarState(uint32_t index, const CarState& state);
    void setLooseParts(uint32_t index, uint8_t bits);
    void finish(uint32_t index, float raceTime, float bestLap);
    void showOffScore(uint32_t index, int32_t score);
    void showOffMove(uint32_t index, int32_t move);
    void setPoints(uint32_t index, int32_t total);
    // Another machine's car, for the race to step and blend.
    RemoteCar* remoteCar(uint32_t machine, uint32_t index);

    // The host's set-up, sent to all as it changes.
    void setDistrict(const std::string& key);
    void setRoute(const std::string& key);
    void setLaps(int32_t laps);
    void setTimeOfDay(int32_t value);
    void setWeather(int32_t value);
    void setCarGroup(int32_t value);
    void setTimeLimit(int32_t minutes);
    // The host moves the session on (0x0a to all). Stage 9 is the launch,
    // which the session makes itself.
    void setStage(int stage);

private:
    SessionPlayer* find(uint32_t machine, uint32_t index);
    void emit(SessionEvent::Kind kind, uint32_t machine = 0, uint32_t index = 0, bool timedOut = false,
              int32_t value = 0);
    void addLocals();
    void onTransport(const LanEvent& e);
    void onMessage(uint32_t from, const std::vector<uint8_t>& m);
    void onPlayerInfo(uint32_t from, const PlayerInfo& info);
    void onSessionState(const SessionState& s);
    void onCarChoice(uint32_t from, const CarChoice& c);
    void onRoster(const Roster& r);
    void onRaceMessage(uint32_t from, const std::vector<uint8_t>& m);
    void onMachineLeft(uint32_t machine, bool timedOut);
    void endSession();
    void endStage();  // every stage change: the race's points, the gone dropped, values cleared
    void retry();     // every 2 s: 0x00 for the unknown, 0x0b at the car choice
    void hostUpdate(float seconds);
    void countdownUpdate(float seconds);
    void raceUpdate(float seconds);
    void clientClock(float seconds);
    void startTheClock();  // host: 0x10 to all, stage 11
    void enterRace();      // stage 12
    void sortPlaces();
    void onFinished(uint32_t machine, const Finished& f);
    void onLeader(uint32_t machine, uint32_t index, bool changed);
    void startRaceEnds();
    float sendPeriod() const;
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
    bool leftLost_ = false;
    uint32_t sequence_ = 0;
    bool watchOnly_ = false;
    RaceOutcome outcome_;
    bool countdown_ = false;
    float countdownTime_ = 0;
    float retryTimer_ = 0;
    RaceRules rules_;
    CareerRules career_;
    std::vector<uint32_t> crewsHome_;  // a team race's machines whose crews are all home, in order
    bool crewHome(uint32_t machine) const;
    void crewFinished(uint32_t machine);
    bool countsDown() const { return !(career_.on && career_.pinkSlip); }
    std::vector<uint32_t> loaded_;  // host: the machines that sent 0x0f
    float startClock_ = 0, raceClock_ = 0, clockAskTimer_ = 0;
    float allDoneTimer_ = 0, placesTimer_ = 0, leaderTimer_ = 0, partsTimer_ = 0;
    bool anyFinished_ = false, warned60_ = false, warned10_ = false;
    std::vector<std::pair<uint32_t, uint32_t>> order_;  // (machine, index)
};

} // namespace net::lan

#pragma once

// Show Off: the arcade ShowOff races, the game's race type 4 ("Cruise"):
// three minutes alone to score stunts (docs/formats/game-modes.md, "Show
// Off"). The game runs a detector per move every frame; points go into a pot
// that is banked 3 s after the last move, times a combo (1..25) that grows
// with every different move, times the car's multiplier. A crash loses the
// pot and part of the combo.
//
// Stepped by game::RaceSession once a step (60 a second, the game's frame).

#include "core/math.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace game {

class ShowOff {
public:
    // The moves (their ids index the game's tables; english.txt 339 + id).
    enum Move {
        HighSpeed = 1,
        HighSpeedReverse = 2,  // named, never detected
        LeftDonut = 3,
        RightDonut = 4,
        LeftDonutReverse = 5,
        RightDonutReverse = 6,
        Bootleg = 7,
        Right360 = 8,
        Left360 = 9,
        Right180 = 10,
        Left180 = 11,
        Boomerang = 12,
        RightJTurn = 13,
        LeftJTurn = 14,
        Drift = 15,
        NitrousDrift = 16,
        Wipeout = 17,
        MegaWipeout = 18,
        CrashAndBurn = 19,
    };

    // What the player's car does this step.
    struct Input {
        core::Vec3 localVelocity;  // m/s, z forward
        core::Vec3 worldVelocity;  // m/s
        core::Vec3 forward;        // the car's nose, world, unit
        float yawRate = 0;         // rad/s (positive: "right", GUESS on screen)
        float steering = 0;        // the input, -1..1
        float throttle = 0;        // 0..1
        bool handbrake = false;
        bool nitro = false;  // firing
        int gear = 2;        // physics::Vehicle::gear(): 0 R, 1 N, 2.. forward
        bool topGear = false;
        float rpm = 0, topTorqueRpm = 0;  // the engine, and the torque curve's last point
        bool smoking = false;             // a wheel and its axle skidding past 0.5 (game::CarEffects)
        float raceTime = 0;               // seconds since the go
        int zone = -1;                    // the unfinished bonus-move zone the car is in (zones()), -1 none
        int crowdZone = -1;               // the first zone it is in, finished or not (its crowd reacts)
    };

    // The bonus-move zones (CRUISE_* markers): each asks for a
    // move (its group: High Speed 1, Doughnut 4, the bootleg 7, 360 8, 180
    // 10, Boomerang 12, J-Turn 13, Drift 15); doing it inside pays combo +5,
    // all of them +25.
    struct Zone {
        int move = 0;              // the group (CRUISE_MOVE; 0: a crowd's zone, no move)
        int label = 0;             // its HUD name, an english.txt line (CRUISE_MESSAGE; 0 none)
        bool crowdCounts = false;  // CRUISE_CROWD: its bonus counts toward the Crowd Pleaser
        bool done = false, counted = false;
        // Its crowd's mood: 0 idle, 1 "ohh" (a move armed), 2
        // laughing (given up), 3 cheering (done), 4 the start's cheer, 5 booing
        // (a wipeout); back to idle when its time runs out.
        int crowd = 0;
        float crowdTime = 0;
        float crowdAge = 0;  // seconds since the mood last changed
    };
    void setZones(std::vector<Zone> zones) { zones_ = std::move(zones); }
    // A marker's CRUISE_MOVE as a move group (the whole name,
    // any case: MaxSpeed, Doughnut, UTurn, m360, m180, JTurn, Drift,
    // Boomerang; the last two hidden, GUESS); 0 for anything else.
    static int zoneMove(const std::string& name);
    // A move group's name on the HUD (english 1562..1569: HIGH SPEED, DONUT,
    // BOOTLEG TURN, 360, 180, BOOMERANG, J-TURN, DRIFT); 0 for none.
    static int zoneLabel(int move);
    const std::vector<Zone>& zones() const { return zones_; }
    int zone() const { return zone_; }  // the one the car is in, -1 none
    // The soundtrack's level, 0..1 (docs/formats/game-modes.md, "Show Off"):
    // eased 20 % a step towards 0.9 in the first 4 s of a cheer or boo of the
    // crowd the car is with, else towards 1.
    float musicLevel() const { return musicLevel_; }

    // The car's multiplier from its value (game::carValue: its VALUE plus
    // its customisation): value x 0.00005 within 1..3, times 1 - the body
    // damage it starts with (a career car's, game::career::bodyDamage), at
    // least 0.3.
    static float carMultiplier(int value, float bodyDamage = 0.0f) {
        return std::max(std::clamp(float(value) * 0.00005f, 1.0f, 3.0f) * (1.0f - bodyDamage), 0.3f);
    }
    // `minutes` of play (3 in the arcade), the car's multiplier (1..3).
    void start(float minutes, float carMultiplier);
    void step(const Input& in, float seconds);
    bool running() const { return running_; }
    bool started() const { return started_; }
    bool timeUp() const { return timeLeft_ <= 0.0f; }

    float timeLeft() const { return std::max(0.0f, timeLeft_); }
    float score() const { return total_; }
    float movePoints() const { return pot_ + draining_; }  // the HUD's MOVE POINTS
    int combo() const { return combo_; }
    static constexpr int kMaxCombo = 25;  // the combo's cap
    float carMultiplier() const { return mult_; }
    bool comboFlash() const { return comboFlash_ > 0.0f; }  // the COMBO readout blinks

    // The on-screen popups, oldest first: a move's or a special's name (by
    // its english.txt line) and its points; "Boring!!" when they count
    // against.
    struct Popup {
        int line = 0;  // english.txt
        float points = 0;
        int count = 0;  // a special's times scored (shown "(n)" from 2)
        bool boring = false;
        float shown = 0;  // seconds left on screen once over
        bool running = false;
    };
    const std::vector<Popup>& popups() const { return popups_; }

private:
    struct Armed {  // a discrete move's state machine
        bool armed = false;
        float time = 0;
        core::Vec3 start;  // the direction stored when armed
        float maxYaw = 0, minYaw = 0;
        bool handbrake = false, backwards = false;
    };
    struct Held {         // a continuous move
        float time = 0;   // the condition held for
        float gap = 0;    // (drift) since it last held
        bool on = false;  // its popup open
        int popup = -1;
        float points = 0;
        float stopSpeed = 0;
    };

    void highSpeed(const Input& in, float dt);
    void donut(const Input& in, int move, float seconds);
    void drift(const Input& in, bool nitrous, float seconds);
    void bootleg(const Input& in, float seconds);
    void turn360(const Input& in, int move, float seconds);
    void turn180(const Input& in, int move, float seconds);
    void boomerang(const Input& in, float seconds);
    void jTurn(const Input& in, int move, float seconds);
    void crash(int move, int comboLoss);    // a crash: the pot lost, the moves in progress dropped
    void clearMoves();                      // every move in progress and the recent ones forgotten
    void award(int move, float base);       // a discrete move: combo x mult x base, at once
    void complete(int move, float points);  // a move done
    void specials();                        // the special moves (combinations)
    void zoneCheck(int move);               // a move inside its zone
    void crowd(int state, float seconds);   // the crowd of the zone the car is in
    void onArm();
    void onDisarm(bool gaveUp);
    int openPopup(int line, float points);
    void addPoints(float points);

    bool running_ = false, started_ = false;
    float timeLeft_ = 0;
    float mult_ = 1;
    int combo_ = 1;
    float pot_ = 0, draining_ = 0, total_ = 0;
    float chain_ = 0;
    float comboIdle_ = 0, comboDecay_ = 0, comboFlash_ = 0;
    float donutTime_ = 0, highSpeedTime_ = 0;  // the session's, for "Boring!!"
    float smoke_ = 0;
    float graceTime_ = 0;
    int lastMove_ = 0;
    std::array<int, 4> history_{};  // canonical ids, oldest first
    std::array<float, 4> since_{};
    std::array<int, 9> specialCount_{};
    int specialLatch_ = -1;
    Held highSpeed_, donuts_[4], drift_, nitrousDrift_;
    Armed bootleg_, turn360_[2], turn180_[2], boomerang_, jTurn_[2];
    core::Vec3 lastVelocity_;
    bool hasLast_ = false;
    std::vector<Popup> popups_;
    std::vector<Zone> zones_;
    int zone_ = -1, crowdZone_ = -1;
    float musicLevel_ = 1.0f;  // musicLevel()
};

} // namespace game

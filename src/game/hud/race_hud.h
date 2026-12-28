#pragma once

// The race HUD's values, as the game fills hud_race when it opens and every
// frame: place, lap, times, speed, gear, the
// rev counter, turbo and nitro gauges, the start countdown, wrong way and
// lap messages, in the car's HUD colours. It writes element ids through
// HudWindow, so it knows nothing of drawing. Element by element:
// docs/formats/race-hud.md.

#include "game/hud/respect_feed.h"
#include "game/race/race_session.h"

#include <array>
#include <string>
#include <vector>

namespace game {

// What the HUD writes into its window (scene::UiScreen behind an adapter).
// Ids as in the .ui file, any case; ids the window lacks are ignored.
class HudWindow {
public:
    virtual ~HudWindow() = default;
    virtual bool has(const std::string& id) const = 0;
    virtual void setText(const std::string& id, const std::string& text) = 0;
    virtual void setVisible(const std::string& id, bool visible) = 0;
    virtual void setValue(const std::string& id, float value) = 0;  // dial sweep (may pass 1) or meter fill
    virtual void setTexture(const std::string& id, const std::string& texture) = 0;
    virtual void setColour(const std::string& id, const float rgba[4]) = 0;
    virtual void setTextColour(const std::string& id, const float rgba[4]) = 0;
    virtual void setNeedleColour(const std::string& id, const float rgba[4]) = 0;
    virtual void setAlpha(const std::string& id, float alpha) = 0;
    virtual void setRect(const std::string& id, float x, float y, float width, float height) = 0;
    // A box's texture coordinates (u0, u1, v0, v1; u0 > u1 mirrors it).
    virtual void setUVs(const std::string& id, float u0, float u1, float v0, float v1) = 0;
    // Every character of the element's font one advance wide: `units` x
    // the screen width / 640 pixels (shared by all elements in that font).
    virtual void setFixedWidth(const std::string& id, float units) = 0;
    // A box the window's file lacks (the game makes some in code), hidden.
    virtual void addBox(const std::string& id, float x, float y, float width, float height,
                        const std::string& texture) = 0;
    // A menu's items as text (Show Off's list of moves) and the highlighted one.
    virtual void setMenuItems(const std::string& id, std::vector<std::string> items) = 0;
    virtual void setSelected(const std::string& id, int item) = 0;
    // The car's HUD colours (panel, text, the brighter of the two) to every
    // element that asks for one by its HudColour (a mod's HUD; docs/port/
    // modding.md, "Menus and HUD"), whatever its name; in split screen to
    // the seat's own (HudSeat, 1 or 2).
    virtual void setHudColours(const float panel[4], const float text[4], const float bright[4], int seat = 1) {
        (void)panel, (void)text, (void)bright, (void)seat;
    }
};

// Player 2's half of hud_split (docs/formats/split-screen.md): the HUD's
// ids for player 1 (SPEED1, MSG1, NOSBG, CURVEWARNING...) turned into
// player 2's (SPEED2, MSG2, NOSBG2, CURVEWARNING2), the rest as they are.
class SeatWindow : public HudWindow {
public:
    explicit SeatWindow(HudWindow& window) : window_(window) {}
    static std::string seatId(const std::string& id);

    bool has(const std::string& id) const override { return window_.has(seatId(id)); }
    void setText(const std::string& id, const std::string& text) override { window_.setText(seatId(id), text); }
    void setVisible(const std::string& id, bool visible) override { window_.setVisible(seatId(id), visible); }
    void setValue(const std::string& id, float value) override { window_.setValue(seatId(id), value); }
    void setTexture(const std::string& id, const std::string& texture) override {
        window_.setTexture(seatId(id), texture);
    }
    void setColour(const std::string& id, const float rgba[4]) override { window_.setColour(seatId(id), rgba); }
    void setTextColour(const std::string& id, const float rgba[4]) override { window_.setTextColour(seatId(id), rgba); }
    void setNeedleColour(const std::string& id, const float rgba[4]) override {
        window_.setNeedleColour(seatId(id), rgba);
    }
    void setAlpha(const std::string& id, float alpha) override { window_.setAlpha(seatId(id), alpha); }
    void setRect(const std::string& id, float x, float y, float width, float height) override {
        window_.setRect(seatId(id), x, y, width, height);
    }
    void setUVs(const std::string& id, float u0, float u1, float v0, float v1) override {
        window_.setUVs(seatId(id), u0, u1, v0, v1);
    }
    void setFixedWidth(const std::string& id, float units) override { window_.setFixedWidth(seatId(id), units); }
    void addBox(const std::string& id, float x, float y, float width, float height,
                const std::string& texture) override {
        window_.addBox(seatId(id), x, y, width, height, texture);
    }
    void setMenuItems(const std::string& id, std::vector<std::string> items) override {
        window_.setMenuItems(seatId(id), std::move(items));
    }
    void setSelected(const std::string& id, int item) override { window_.setSelected(seatId(id), item); }
    void setHudColours(const float panel[4], const float text[4], const float bright[4], int) override {
        window_.setHudColours(panel, text, bright, 2);
    }

private:
    HudWindow& window_;
};

// A race time as the HUD prints it: "mm:ss:hh", the last
// field frac(seconds) x 99 (0..98, as the game), truncated; negative as 0.
std::string formatRaceTime(float seconds);

class RaceHud {
public:
    static constexpr float kNitroTank = 15.0f;  // the N2O meter shows nitro left x 1/15

    struct Options {
        bool mph = true;  // speed in mph (the game's option); false: km/h
        // The car's HUD colours (0..1): the panels' and the readouts'.
        // Default: a new car record's, [DialColour] 5, the blue
        // (docs/formats/car-defs.md, "HUD colours").
        float panel[3] = {38 / 255.0f, 39 / 255.0f, 194 / 255.0f};
        float text[3] = {182 / 255.0f, 182 / 255.0f, 253 / 255.0f};
        // Circuit and point-to-point races fade the record panels out after
        // the start and back after each lap; other races keep them.
        bool fadeRecords = true;
        // The route's lap record (seconds; 300 or more: none), from the
        // records (assets::parseHighScores, assets::findRouteTable).
        float lapRecord = 300.0f;
        // Show Off: the route's top score from the same records (0: none).
        int topScore = 0;
        // The driving aids (the options' AIDS_BUT, on by default): the
        // curve arrow and "SLOW DOWN" / "BRAKE NOW!". Sprints have neither,
        // the speed challenge only the arrow.
        bool aids = true;
        bool splits = true;  // SPLIT1 (not in sprints)
        bool feed = true;    // the race feed (finishers, leaders, wipe-outs): circuit and point-to-point races
        // A sprint's heat (0-based) of how many: "HEAT n / N" at its start,
        // and the gear changes judged (EARLY / OPTIMUM / LATE CHANGE).
        bool sprint = false;
        int heat = 0, heats = 1;
        bool aidArrow = true, aidText = true;
        bool countdown = true;  // 3, 2, 1, GO
        // Split screen's hud_split (docs/formats/split-screen.md, "HUD"):
        // the player (0 top, 1 bottom; -1 not split). Their curve arrow in
        // their half, no "behind you" triangles, WINNER over their half once
        // they finish. (Player 2's element ids: SeatWindow.)
        int splitSeat = -1;
    };

    // `strings`: the game's string table (english.txt lines).
    RaceHud(HudWindow& window, std::vector<std::string> strings, const Options& options);

    // When the window opens: colours, units, what starts hidden.
    void open(const RaceSession& session, int player);
    // The player's options changed (the pause's OPTIONS): the speed's unit
    // and the driver aids, as open() would set them.
    void setPlayerOptions(const RaceSession& session, bool mph, bool aidArrow, bool aidText);
    // A car's colour (its paint, 0..1) for the "behind you" triangles;
    // white until set.
    void setCarColour(int car, const float rgb[3]);
    // The lap record as the race left it: lowered when the player beats it.
    float lapRecord() const { return lapRecord_; }
    // Every frame, `seconds` since the last.
    void update(const RaceSession& session, int player, float seconds);
    // A notice in MSG1 after the one showing (a LAN race's: the leader, the
    // race's end).
    void notice(const std::string& text, float seconds) { queue(text, seconds); }
    // A career race's respect, after update(): the RESPECT readout and the
    // feed's messages (the feed updated first).
    void respect(RespectFeed& feed, float seconds);

private:
    std::string text(size_t line) const;  // a line of the string table, or ""
    // MSG1 now, in `colour` (null: the HUD's own).
    void message(const std::string& text, float seconds = 2.0f, const float* colour = nullptr);
    // After the one showing; the queue holds 10, more are dropped.
    void queue(const std::string& text, float seconds, const float* colour = nullptr);
    void clearMessages();                        // the queue and what is showing
    void showUnits(const RaceSession& session);  // MPH1, a Speed challenge's target

    HudWindow& window_;
    std::vector<std::string> strings_;
    Options options_;
    // Countdown (COUNTDOWN1): the next count to show, the image's size.
    int count_ = 0;
    bool countDone_ = false;
    float countSize_ = 0;
    bool countShown_ = false;
    float wrongWay_ = 0;       // WRONGWAY1's fade, 0..1
    float recordFade_ = 1e7f;  // seconds left of the record panels
    int lapsSeen_ = 0;         // to spot a completed lap
    int leadChangesSeen_ = 0;  // to spot a new race leader
    int wipeOutsSeen_ = 0;     // ... and an AI car wiping out
    int outsSeen_ = 0;         // an elimination: a car out, and the warning before one
    bool eliminationTold_ = false, outSoonTold_ = false;
    int finishersSeen_ = 0;     // ... and a car finishing
    bool limiterHigh_ = false;  // the rev needle's flicker at the limiter
    float limiterClock_ = 0;    // s into the limiter needle's current position
    bool nitroLow_ = false, nitroEmpty_ = false;
    RaceSession::Challenge challenge_ = RaceSession::Challenge::None;
    // Its target is a speed (Speed, or a speed sprint's at the line).
    bool speedChallenge() const {
        return challenge_ == RaceSession::Challenge::Speed || challenge_ == RaceSession::Challenge::FinishSpeed;
    }
    bool speedReachedSeen_ = false;  // the Speed challenge's target reached, as last seen
    bool lineSpeedTold_ = false;     // a speed sprint: that the speed counts at the line
    bool steeringSeen_ = false, turboSeen_ = false, leakSeen_ = false;  // the damage messages shown
    int lastGear_ = -1;
    bool winnerShown_ = false;  // split screen: WINNER over this player's half  // the player's gear last frame (a
                                // sprint's shift messages)
    // Messages waiting for MSG1 (the game's queue).
    struct Queued {
        std::string text;
        float seconds = 0;
        bool coloured = false;
        std::array<float, 4> colour{};
    };
    std::vector<Queued> queued_;
    float messageColour_[4] = {1, 1, 1, 1};  // MSG1's own
    // RESPECT: the value last shown, its flash's time left and blink clock.
    int respectShown_ = 0;
    float respectFlash_ = 0, respectBlink_ = 0;
    bool showOffOpened_ = false;  // Show Off's start messages queued
    float blink_ = 0;             // the COMBO readout's blink clock
    float zoneBlink_ = 0.5f;      // the zone name's flash
    int topScore_ = 0;            // the RECORD panel: max(record, the live score)
    int lastCombo_ = 1;           // the combo last frame (MAX COMBO as it reaches the cap)
    void showOff(const RaceSession& session, float seconds);
    float lastRpm_ = 0;  // and its revs then
    std::vector<std::array<float, 3>> carColours_;
    std::string message_;  // MSG1, shown kMessageTime
    float messageLeft_ = 0;
    float lapRecord_ = 300.0f;
    // The driving aids: the arrow's fade timer and alpha (
    //), the text's fade, "BRAKE NOW!" latched and
    // its flash.
    float arrowTimer_ = 0, arrowAlpha_ = 0, aidFade_ = 0;
    // SPLIT1, CARAHEAD, CARBEHIND: the session's event counts seen, and
    // each text's time left.
    int splitsSeen_ = 0, aheadSeen_ = 0, behindSeen_ = 0;
    float splitLeft_ = 0, aheadLeft_ = 0, behindLeft_ = 0;
    void splitTexts(const RaceSession& session, int player, float seconds);
    bool brakeNow_ = false, aidFlash_ = false;
    float aidFlashClock_ = 0;  // s into the current flash state
    void drivingAids(const RaceSession& session, int player, float seconds);
};

} // namespace game

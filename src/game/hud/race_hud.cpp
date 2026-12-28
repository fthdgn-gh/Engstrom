#include "game/hud/race_hud.h"

#include "assets/frontend/languages.h"
#include "core/text.h"
#include "game/hud/accessibility.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>

namespace game {

namespace {

// english.txt lines the HUD prints.
constexpr size_t kTextNewBestLap = 30, kTextFastestLap = 31, kTextNewLapRecord = 32, kTextLapComplete = 33,
                 kTextSt = 37, kTextNitroLow = 87, kTextNitroEmpty = 88, kTextSteeringDamaged = 761,
                 kTextTurboDamaged = 762, kTextNitroLeak = 763, kTextMph = 1494, kTextKph = 1495, kTextFinalLap = 1771,
                 kTextSlowDown = 1844, kTextBrakeNow = 1845, kTextCarAhead = 35, kTextCarBehind = 36, kTextSplit = 1773,
                 kTextFirstPlace = 1776, kTextHasFinished = 1774, kTextCrewNames = 117, kTextNewLeader = 1633,
                 kTextHasWipedOut = 1775, kTextTarget = 43, kTextSpeedAchieved = 45, kTextAchieveTargetSpeed = 46,
                 kTextDriveFaster = 47, kTextOptimumChange = 78, kTextEarlyChange = 79, kTextLateChange = 80,
                 kTextHeat = 554, kTextBoring = 371, kTextCarMultiplier = 776, kTextTargetScore = 777,
                 kTextMaxCombo = 1915;
constexpr float kSplitTime = 2.0f, kGapTime = 3.0f;  // seconds shown
// The curve arrow, made when the HUD opens, and its colours by bend
// size; the text's thresholds (m/s over the advisory speed).
constexpr float kArrowX = 0.45f, kArrowY = 0.185f, kArrowWidth = 0.1f, kArrowHeight = 0.1333f;
constexpr float kSplitCountY1 = 0.166f, kSplitCountY2 = 0.594f;  // hud_split's COUNTDOWN1/2 middles
constexpr float kSplitLowerY = 0.502f, kSplitHalf = 0.496f;      // the WINNER box's place in the lower half, its height
// Split screen's, per half (docs/formats/split-screen.md, "HUD").
constexpr float kSplitArrowX = 0.445f, kSplitArrowY1 = 0.148f, kSplitArrowY2 = 0.604f, kSplitArrowHeight = 0.077f;
constexpr float kArrowAlpha = 0.5f;
constexpr uint32_t kArrowColours[3] = {0xff159b02, 0xffe8e003, 0xffb90505};
constexpr Signal kArrowSignals[3] = {Signal::Good, Signal::Caution, Signal::Bad};
constexpr float kAidMinSpeed = 10.0f, kAidRange = 30.0f, kBrakeNow = 28.5f;
constexpr float kAidFadeIn = 0.7f, kAidFadeOut = 2.5f;  // per second
// "BRAKE NOW!" swaps red and white once a game frame (1/60 s): 30 flashes a
// second whatever the display's rate (at 120 Hz a per-frame swap blends to
// pink). The rev needle's limiter flicker uses the same clock.
constexpr float kAidFlashStep = 1.0f / 60.0f;

constexpr float kMphPerMs = 2.235f;
constexpr float kKphPerMs = 3.6f;
constexpr float kDriveFasterTime = 1.5f;
constexpr float kDriveFasterMargin = 15.0f;  // mph over the target it warns within
// The countdown image: grows by kCountGrowth screen fractions a second from
// a point at (0.5, 0.25), fades once it is kCountFade wide and goes at kCountGone.
constexpr float kCountGrowth = 0.5f, kCountFade = 0.125f, kCountGone = 0.375f;
// The "behind you" triangles: kRivals boxes made when the HUD opens,
// one per entry of the player's nearby-car list. A car shows when it is
// within kRivalRange to the side and between kRivalNear and kRivalRange
// behind (cm), and behind in the race too; its triangle sits
// kRivalSpread x (side / kRivalSide, at most 1) from the screen's middle,
// its alpha kRivalAlpha less its distance behind / kRivalRange.
constexpr int kRivals = 5;
constexpr float kRivalY = 0.881f, kRivalWidth = 0.094f, kRivalHeight = 0.135f;
constexpr float kRivalRange = 4000.0f, kRivalNear = 200.0f, kRivalSide = 600.0f, kRivalSpread = 0.4f;
constexpr float kRivalAlpha = 0.8f;
// A lap record the game has none of (300 s) prints as this.
const char* const kNoRecord = "--:--:--";
constexpr float kNoRecordTime = 300.0f;

void rgba(const float rgb[3], float out[4]) {
    out[0] = rgb[0];
    out[1] = rgb[1];
    out[2] = rgb[2];
    out[3] = 1.0f;
}

// The game compares the two colours as 0xAARRGGBB numbers and takes the larger.
uint32_t packed(const float rgb[3]) {
    const auto byte = [](float v) { return uint32_t(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
    return 0xff000000u | byte(rgb[0]) << 16 | byte(rgb[1]) << 8 | byte(rgb[2]);
}

std::string number(const char* format, int value) {
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, format, value);
    return buffer;
}

// The record panels' alpha for `t` seconds left: fading in over
// the first second of a 4 s showing, out over the last.
float recordAlpha(float t) {
    if (t > 3.0f && t < 4.0f) return 4.0f - t;
    if (t < 1.0f) return std::max(t, 0.0f);
    return 1.0f;
}

} // namespace

std::string formatRaceTime(float seconds) {
    if (!(seconds > 0.0f)) seconds = 0.0f;
    const int minutes = int(seconds) / 60;
    const float s = std::max(seconds - 60.0f * float(minutes), 0.0f);
    const int whole = int(s);
    const int hundredths = int((s - float(whole)) * 99.0f);
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, "%02d:%02d:%02d", minutes, whole, hundredths);
    return buffer;
}

RaceHud::RaceHud(HudWindow& window, std::vector<std::string> strings, const Options& options)
    : window_(window), strings_(std::move(strings)), options_(options) {}

std::string RaceHud::text(size_t line) const {
    return line < strings_.size() ? strings_[line] : std::string();
}

void RaceHud::message(const std::string& text, float seconds, const float* colour) {
    message_ = text;
    messageLeft_ = seconds;
    window_.setText("MSG1", text);
    window_.setTextColour("MSG1", colour ? colour : messageColour_);
    window_.setVisible("MSG1", true);
}

void RaceHud::queue(const std::string& text, float seconds, const float* colour) {
    if (messageLeft_ <= 0.0f) {
        message(text, seconds, colour);
        return;
    }
    constexpr size_t kQueueSize = 10;  // the showing one included
    if (queued_.size() + 1 >= kQueueSize) return;
    Queued q{text, seconds, colour != nullptr, {}};
    if (colour) std::copy(colour, colour + 4, q.colour.begin());
    queued_.push_back(q);
}

void RaceHud::clearMessages() {
    queued_.clear();
    messageLeft_ = 0;
    window_.setText("MSG1", "");
}

void RaceHud::showOff(const RaceSession& session, float seconds) {
    // hud_cruise (docs/formats/game-modes.md
    // "Show Off"): the score, the combo, the points at stake, the time left
    // and the list of moves.
    const ShowOff& so = *session.showOff();
    if (!showOffOpened_) {
        // The first frame: the target and the car's multiplier (8 s, 5 s).
        showOffOpened_ = true;
        queue(text(kTextTargetScore) + " " + core::withThousands(int(session.challengeTarget())), 8.0f);
        char mult[32];
        // (The run starts at the go; this is the multiplier it will take.)
        std::snprintf(mult, sizeof mult, " x%.1f", double(session.showOffMultiplier()));
        queue(text(kTextCarMultiplier) + mult, 5.0f);
        for (const char* id : {"MPLAY1", "MPLAY2", "MPLAY3", "WR_TOPSCORE", "MENUPOINTS"}) {
            window_.setVisible(id, false);
        }
    }
    // The bonus-move panel is always there; the zone's move name flashes in
    // it (a quarter second on, a quarter off) while the car is in a zone not
    // yet done.
    const int zone = so.zone();
    const int label = zone >= 0 && zone < int(so.zones().size()) ? so.zones()[size_t(zone)].label : 0;
    if (label == 0) {
        zoneBlink_ = 0.5f;
        window_.setText("REGIONMESSAGE", "");
    } else {
        zoneBlink_ -= seconds;
        if (zoneBlink_ <= 0.0f) zoneBlink_ = 0.5f;
        window_.setText("REGIONMESSAGE", zoneBlink_ > 0.25f ? text(size_t(label)) : std::string());
    }
    window_.setText("SCORE", std::to_string(int(so.score())));
    // The RECORD panel: the route's top score, or the live score once it is
    // past it; plain digits, 0 with no record (game-modes.md, "Show Off").
    topScore_ = std::max({topScore_, options_.topScore, int(so.score())});
    window_.setText("TOPSCORE", std::to_string(topScore_));
    window_.setText("POINTS", std::to_string(int(so.movePoints())));
    // The combo blinks (a quarter second on, a quarter off) while it changes.
    blink_ += seconds;
    window_.setText("COMBO", "x" + std::to_string(so.combo()));
    window_.setVisible("COMBO", !so.comboFlash() || std::fmod(blink_, 0.5f) < 0.25f);
    // Each time the combo reaches its cap: "MAX COMBO MULTIPLIER", 2.5 s.
    if (so.combo() >= ShowOff::kMaxCombo && lastCombo_ < ShowOff::kMaxCombo) message(text(kTextMaxCombo), 2.5f);
    lastCombo_ = so.combo();
    window_.setText("TIME1", formatRaceTime(so.started() ? so.timeLeft() : 180.0f));
    // The moves, newest last: the name (or "Boring!!" when they count
    // against) and a special's count. Their points show only in MOVE POINTS:
    // the window's points column (MENUPOINTS) sits off the top of the screen
    // in black on a clear box, so the game never shows it.
    std::vector<std::string> lines;
    for (const ShowOff::Popup& p : so.popups()) {
        std::string line = text(size_t(p.boring ? kTextBoring : p.line));
        if (p.count > 1) line += " (" + std::to_string(p.count) + ")";
        lines.push_back(line);
    }
    window_.setMenuItems("MENU", lines);
    window_.setSelected("MENU", int(lines.size()) - 1);
}

void RaceHud::setCarColour(int car, const float rgb[3]) {
    if (car < 0) return;
    if (size_t(car) >= carColours_.size()) carColours_.resize(size_t(car) + 1, {1, 1, 1});
    carColours_[size_t(car)] = {rgb[0], rgb[1], rgb[2]};
}

void RaceHud::showUnits(const RaceSession& session) {
    window_.setText("MPH1", this->text(options_.mph ? kTextMph : kTextKph));
    // A challenge's record panel shows its target instead, always: "TARGET"
    // over the lap time, or the speed and its unit.
    if (challenge_ == RaceSession::Challenge::None) return;
    window_.setText("LR_LAPTIME1", this->text(kTextTarget));
    const float target = session.challengeTarget();
    if (speedChallenge()) {
        const int shown = int(std::lround(options_.mph ? target : target * 1.609f));
        window_.setText("LR_TIME1", std::to_string(shown) + " " + this->text(options_.mph ? kTextMph : kTextKph));
    } else {
        window_.setText("LR_TIME1", formatRaceTime(target));
    }
}

void RaceHud::setPlayerOptions(const RaceSession& session, bool mph, bool aidArrow, bool aidText) {
    options_.mph = mph;
    options_.aidArrow = aidArrow;
    options_.aidText = aidText;
    // An aid turned off goes at once.
    if (!aidArrow) {
        window_.setVisible("CURVEWARNING", false);
        arrowTimer_ = arrowAlpha_ = 0.0f;
    }
    if (!aidText) window_.setText("DRIVERAID1", "");
    showUnits(session);
}

void RaceHud::open(const RaceSession& session, int player) {
    // Colours: the panels take the car's panel colour, the readouts its
    // text colour, the needle and messages the larger of the two.
    float panel[4], text[4];
    rgba(options_.panel, panel);
    rgba(options_.text, text);
    // (The race HUD's and Show Off's elements alike; each window has its own.)
    for (const char* id :
         {"REVSBG1", "MAPGLOW", "DIGITAL_BG_TIME1", "DIGITAL_BG_BEST", "DIGITAL_BG_RECORD1", "DIGITAL_BG_WORLD1",
          "DIGITAL_BG_SCORE1", "DIGITAL_BG_POINTS", "DIGITAL_BG_COMBO1", "DIGITAL_BG_BONUS"}) {
        window_.setColour(id, panel);
    }
    for (const char* id : {"SPEED1", "GEAR1", "TIME1", "LR_TIME1", "WR_TIME1", "BEST", "SCORE", "POINTS", "COMBO",
                           "REGIONMESSAGE", "TOPSCORE", "WR_TOPSCORE", "SPEEDCHALLENGE"}) {
        window_.setTextColour(id, text);
    }
    const float* brighter = packed(options_.panel) > packed(options_.text) ? panel : text;
    window_.setNeedleColour("REVS1", brighter);
    std::copy(brighter, brighter + 4, messageColour_);
    window_.setTextColour("MSG1", brighter);
    // A mod's "bright" is the one that looks lighter: the game compares the
    // packed colours, red first (a grey-green panel over a vivid green text).
    const auto luminance = [](const float c[4]) { return 0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2]; };
    window_.setHudColours(panel, text, luminance(panel) > luminance(text) ? panel : text);
    // The digital readouts' font advances 12 units (at 640 wide) for every
    // character (read from the running game: 36 px at 1920).
    for (const char* id : {"TIME1", "LR_TIME1", "WR_TIME1", "BEST"}) window_.setFixedWidth(id, 12.0f);

    // Hidden: the world record (no online stats), the countdown until it
    // counts, career respect, the gear light (never shown), and what other
    // handlers own (replay, crew orders).
    for (const char* id : {"DIGITAL_BG_WORLD1", "WR_TIME1", "WR_LAPTIME1", "COUNTDOWN1", "RESPECT", "RESPECT_ICON",
                           "RESPECT_TEXT", "GEARLIGHT1", "RP_NEXTCARTEXT", "RP_NEXTCAR", "RP_PREVCARTEXT", "RP_PREVCAR",
                           "DPAD1", "DPAD2", "DPAD3", "DPADCONTROL01", "DPADCONTROL02", "DPADCONTROL03"}) {
        window_.setVisible(id, false);
    }
    // Texts set later, empty until then.
    for (const char* id : {"MSG1", "CARAHEAD", "CARBEHIND", "SPLIT1", "DRIVERAID1"}) window_.setText(id, "");
    lapRecord_ = options_.lapRecord;
    window_.setText("LR_TIME1", lapRecord_ >= kNoRecordTime ? kNoRecord : formatRaceTime(lapRecord_));
    challenge_ = session.challenge();
    showUnits(session);
    // hud_solo's speed box is the Speed challenge's (filled for type 2 only,
    //): hidden in the others (GUESS: how the game hides it).
    if (!speedChallenge()) {
        for (const char* id : {"SPEEDCHALLENGEBG", "SPEEDCHALLENGE", "SPEEDCHALLENGE_TITLE"})
            window_.setVisible(id, false);
    }
    speedReachedSeen_ = lineSpeedTold_ = false;
    lastGear_ = -1;
    // A sprint heat's start: "HEAT n / N" for 4 s.
    if (options_.sprint && options_.heats > 0) {
        message(
            this->text(kTextHeat) + " " + std::to_string(options_.heat + 1) + " / " + std::to_string(options_.heats),
            4.0f);
    }

    // Parts: the turbo needle without a turbo, the nitro meter without nitrous.
    const physics::Vehicle& car = *session.car(player).vehicle;
    if (car.upgrades().turbo == 1.0f) window_.setVisible("TURBO1", false);
    if (car.upgrades().nitroAmount <= 0.0f) {
        window_.setVisible("NOSBG", false);
        window_.setVisible("NOSMETER1", false);
    }

    const bool split = options_.splitSeat >= 0;
    for (int i = 0; i < kRivals && !split; ++i) {
        const std::string id = "RIVAL" + std::to_string(i);
        window_.addBox(id, 0, kRivalY, kRivalWidth, kRivalHeight, "ui_behindyou");
        window_.setVisible(id, false);
    }
    // Split screen: WINNER and its box wait for the finish.
    winnerShown_ = false;
    window_.setVisible("WINNER1", false);
    window_.setVisible("WINNERBOX1", false);

    splitsSeen_ = session.car(player).splits;
    aheadSeen_ = session.car(player).gapsAhead;
    behindSeen_ = session.car(player).gapsBehind;
    splitLeft_ = aheadLeft_ = behindLeft_ = 0;

    if (split) {  // in the player's half
        window_.addBox("CURVEWARNING", kSplitArrowX, options_.splitSeat == 0 ? kSplitArrowY1 : kSplitArrowY2,
                       kArrowWidth, kSplitArrowHeight, "ui_arrow01");
    } else {
        window_.addBox("CURVEWARNING", kArrowX, kArrowY, kArrowWidth, kArrowHeight, "ui_arrow01");
    }
    window_.setVisible("CURVEWARNING", false);
    arrowTimer_ = arrowAlpha_ = aidFade_ = 0;
    brakeNow_ = aidFlash_ = false;
    aidFlashClock_ = 0;

    count_ = int(session.countdown());
    countDone_ = count_ == 0;
    countShown_ = false;
    wrongWay_ = 0;
    // (Opened mid-race, e.g. a replay started part way: as if open from the start.)
    recordFade_ = options_.fadeRecords && challenge_ == RaceSession::Challenge::None ? 3.0f - session.raceTime() : 1e7f;
    lapsSeen_ = session.car(player).race.laps();
    leadChangesSeen_ = session.leadChanges();
    finishersSeen_ = session.finishers();
    limiterHigh_ = false;
    nitroLow_ = nitroEmpty_ = false;
    messageLeft_ = 0;
}

void RaceHud::update(const RaceSession& session, int player, float seconds) {
    const RaceSession::Car& me = session.car(player);
    const RaceProgress& race = me.race;
    const physics::Vehicle& car = *me.vehicle;

    // Place: "-" until the car first crosses the start, then n + "st".."th"
    // (the suffix only for 1st to 6th), out of the field.
    if (race.laps() < 1) {
        window_.setText("POS1", "-");
        window_.setText("POSTH1", "");
    } else {
        const int place = std::max(1, session.position(player));
        window_.setText("POS1", number("%d", place));
        window_.setText("POSTH1", place <= 6 ? text(kTextSt + size_t(std::min(place, 4) - 1)) : "");
    }
    window_.setText("POSNUM1", number("/%d", session.carCount() - session.outs()));  // (the cars still in)

    // Lap: the one being driven (capped at the race's), out of the race's.
    const int lap = std::min(race.laps(), session.laps());
    window_.setText("LAP1", lap < 1 ? "-" : number("%d", lap));
    window_.setText("LAPNUM1", number("/%d", session.laps()));

    // Times: this lap, and the best lap (00:00:00 until there is one).
    window_.setText("TIME1", formatRaceTime(race.lapTime()));
    if (session.showOff()) showOff(session, seconds);
    window_.setText("BEST", formatRaceTime(race.bestLap()));

    // A completed lap: the record panels show again, and a message.
    if (race.laps() > lapsSeen_ && lapsSeen_ >= 1) {
        if (options_.fadeRecords && challenge_ == RaceSession::Challenge::None) recordFade_ = 4.0f;
        // The best lap against the record (the world record's line first in
        // the game; no online stats here): beaten, it becomes the record.
        if (challenge_ != RaceSession::Challenge::None) {
            // (the panel holds the target)
        } else if (race.bestLap() > 0.0f && race.bestLap() < lapRecord_) {
            lapRecord_ = race.bestLap();
            window_.setText("LR_TIME1", formatRaceTime(lapRecord_));
            message(text(kTextNewLapRecord));
        } else if (race.laps() == session.laps()) {
            message(text(kTextFinalLap));
        } else if (me.lastLapFastest) {
            message(text(kTextFastestLap));  // the fastest of anyone in the race so far
        } else if (race.lastLapBest()) {
            message(text(kTextNewBestLap));
        } else {
            message(text(kTextLapComplete));
        }
    }
    lapsSeen_ = race.laps();
    // The race feed (after 5 s of racing), the first of: a car
    // has finished, "<driver> <CREW> HAS FINISHED"; a new leader, "1ST
    // PLACE" when it is this car, else "NEW LEADER: <driver> - <CREW>"; an
    // AI car wiped out, "<CREW> <driver>: HAS WIPED OUT" (the crews' names
    // english.txt 117 + crew, upper case). Not ported: the player's own and
    // crew 0's names (where the game takes them is open), so those cars
    // have no line.
    const bool finisher = session.finishers() != finishersSeen_;
    const bool newLeader = session.leadChanges() != leadChangesSeen_;
    const bool wipeOut = session.wipeOuts() != wipeOutsSeen_;
    finishersSeen_ = session.finishers();
    leadChangesSeen_ = session.leadChanges();
    wipeOutsSeen_ = session.wipeOuts();
    const auto named = [&](int who) {
        return who >= 0 && who != player && session.car(who).crew > 0 && !session.car(who).driverName.empty();
    };
    const auto crewName = [&](int who) { return text(kTextCrewNames + size_t(session.car(who).crew)); };
    if (options_.feed && session.raceTime() >= 5.0f) {
        if (finisher) {
            const int who = session.lastFinisher();
            if (named(who)) message(session.car(who).driverName + " " + crewName(who) + " " + text(kTextHasFinished));
        } else if (newLeader) {
            const int who = session.leader();
            if (who == player) {
                message(text(kTextFirstPlace));
            } else if (named(who)) {
                message(text(kTextNewLeader) + ": " + session.car(who).driverName + " - " + crewName(who));
            }
        } else if (wipeOut) {
            const int who = session.wipedOut();
            if (named(who)) message(crewName(who) + " " + session.car(who).driverName + ": " + text(kTextHasWipedOut));
        }
    }
    if (session.elimination() && !me.finished) {
        if (!eliminationTold_ && session.raceTime() > 0.0f) {
            message(assets::portText(session.eliminationLeft() >= 0.0f ? "elimination.timed" : "elimination.laps"),
                    3.0f);
            eliminationTold_ = true;
        }
        if (session.outs() != outsSeen_) {
            const int who = session.lastOut();
            if (named(who)) {
                message(assets::portText("elimination.out") + ": " + session.car(who).driverName + " - " +
                        crewName(who));
            }
            outsSeen_ = session.outs();
            outSoonTold_ = false;
        }
        // The timed one's last seconds, to whoever is last.
        if (const float left = session.eliminationLeft(); left >= 0.0f && left <= 5.0f && !outSoonTold_) {
            if (me.place == session.carCount() - session.outs()) message(assets::portText("elimination.soon"));
            outSoonTold_ = true;
        }
    }
    if (session.raceTime() > 0.0f) recordFade_ -= seconds;
    const float records = recordAlpha(recordFade_);
    for (const char* id : {"DIGITAL_BG_RECORD1", "LR_TIME1", "LR_LAPTIME1", "TOPSCORE"}) window_.setAlpha(id, records);

    // Speed, three digits, in the chosen units.
    const float speed = std::fabs(car.forwardSpeed()) * (options_.mph ? kMphPerMs : kKphPerMs);
    window_.setText("SPEED1", number("%03d", int(speed)));
    if (speedChallenge()) window_.setText("SPEEDCHALLENGE", number("%03d", int(speed)));
    if (challenge_ == RaceSession::Challenge::Speed) {
        // : SPEED ACHIEVED as the target is reached; before it,
        // ACHIEVE TARGET SPEED in the race's 6th, 8th and 10th second; after
        // it, DRIVE FASTER within 15 mph of the target when no other message shows.
        const float t = race.raceTime();
        if (session.speedReached() && !speedReachedSeen_) {
            message(text(kTextSpeedAchieved));
        } else if (!session.speedReached() && messageLeft_ <= 0.0f &&
                   ((t >= 5.0f && t < 6.0f) || (t >= 7.0f && t < 8.0f) || (t >= 9.0f && t < 10.0f))) {
            message(text(kTextAchieveTargetSpeed));
        } else if (session.speedReached() && messageLeft_ <= 0.0f && !me.finished) {
            const core::Vec3 v = car.velocity();
            const float mph = std::sqrt(core::dot(v, v)) * kMphPerMs;
            if (mph < session.challengeTarget() + kDriveFasterMargin) message(text(kTextDriveFaster), kDriveFasterTime);
        }
        speedReachedSeen_ = session.speedReached();
    }
    if (challenge_ == RaceSession::Challenge::FinishSpeed && !me.finished) {
        // Engstrom's speed sprint: only the speed over the line counts, so it
        // says so in the countdown (the gear changes' messages follow the go),
        // and again when the target is reached before it.
        const bool reached = car.forwardSpeed() * kMphPerMs >= session.challengeTarget();
        if (!lineSpeedTold_) {
            message(assets::portText("challenges.at_the_line"), 4.0f);
            lineSpeedTold_ = true;
        } else if (reached && !speedReachedSeen_) {
            message(assets::portText("challenges.hold_it"));
            speedReachedSeen_ = true;
        }
    }

    // Gear: R, N, 1..6 (7, 8 with J1CustomCars).
    const int gear = car.gear();
    if (gear == 0) {
        window_.setText("GEAR1", "R");
    } else if (gear == 1) {
        window_.setText("GEAR1", "N");
    } else if (gear <= 9) {  // (J1CustomCars: up to 8)
        window_.setText("GEAR1", number("%d", gear - 1));
    }
    window_.setVisible("GEARLIGHT1", false);

    // Revs: the share of PowerRangeMax (up to 1.2); past 97.5% of the
    // torque curve's top the needle flickers between 1.1 and 1.15.
    const float rpm = car.rpm();
    float revs;
    if (rpm <= 0.975f * car.curveTopRpm()) {
        revs = car.powerRangeMax() > 0.0f ? std::clamp(rpm / car.powerRangeMax(), 0.0f, 1.2f) : 0.0f;
    } else {
        // Once a game frame (1/60 s), whatever the display's rate.
        limiterClock_ += seconds;
        while (limiterClock_ >= kAidFlashStep) {
            limiterClock_ -= kAidFlashStep;
            limiterHigh_ = !limiterHigh_;
        }
        revs = limiterHigh_ ? 1.15f : 1.1f;
    }
    window_.setValue("REVS1", revs);

    // Turbo: the engine's spool, none in neutral.
    if (car.upgrades().turbo != 1.0f) window_.setValue("TURBO1", gear == 1 ? 0.0f : car.turboSpool());

    // Nitro left, and its warnings.
    if (car.upgrades().nitroAmount > 0.0f) {
        window_.setValue("NOSMETER1", car.nitroLeft() / RaceHud::kNitroTank);
        if (car.nitroLeft() < 2.0f && !nitroLow_) {
            nitroLow_ = true;
            message(text(kTextNitroLow));
        }
        if (car.nitroLeft() < 0.01f && !nitroEmpty_) {
            nitroEmpty_ = true;
            message(text(kTextNitroEmpty));
        }
        // Filled again (free roam): the warnings count anew.
        if (car.nitroLeft() >= RaceHud::kNitroTank * 0.5f) nitroLow_ = nitroEmpty_ = false;
    }

    // A sprint judges every gear change: the revs at the change
    // against the power band's top, within 150 rpm "OPTIMUM CHANGE".
    if (options_.sprint) {
        if (lastGear_ >= 0 && car.gear() != lastGear_ && car.gear() > 1 && lastGear_ > 1) {
            const float off = lastRpm_ - car.powerRangeMax();
            message(text(off < -150.0f ? kTextEarlyChange : off > 150.0f ? kTextLateChange : kTextOptimumChange));
        }
        lastGear_ = car.gear();
        lastRpm_ = car.rpm();
    }

    // The damage's failures, each once: a 2 s message (and the
    // race audio's `warning`); the leak's only while there is nitro left.
    const CarDamage& damage = me.damage;
    if (damage.steeringDamaged() && !steeringSeen_) message(text(kTextSteeringDamaged));
    if (damage.turboBlown() && !turboSeen_) message(text(kTextTurboDamaged));
    if (damage.nitroLeaking() && !leakSeen_ && car.nitroLeft() > 0.0f) message(text(kTextNitroLeak));
    steeringSeen_ = damage.steeringDamaged();
    turboSeen_ = damage.turboBlown();
    leakSeen_ = damage.nitroLeaking();

    // The countdown: 3, 2, 1 as the start timer drops below each, GO at 0.
    // Each image grows from a point and fades.
    if (options_.countdown && !countDone_) {
        const float t = session.countdown();
        const char* image = nullptr;
        if (t < float(count_)) {
            if (count_ == 3) image = "ui_start_03";
            if (count_ == 2) image = "ui_start_02";
            if (count_ == 1) image = "ui_start_01";
            --count_;
        }
        if (count_ <= 0 && t == 0.0f && !image) {
            image = "ui_start_go";
            countDone_ = true;
        }
        if (image) {
            window_.setTexture("COUNTDOWN1", image);
            countSize_ = 0;
            countShown_ = true;
        }
    }
    if (countShown_) {
        countSize_ += kCountGrowth * seconds;
        const float white[4] = {1, 1, 1, std::clamp(1.0f - 2.0f * (countSize_ - kCountFade), 0.0f, 1.0f)};
        window_.setColour("COUNTDOWN1", white);
        // Split screen: from the middle of the player's own COUNTDOWN
        // element, in their half (a port choice: where the game draws
        // player 2's is open, docs/formats/split-screen.md).
        const float y = options_.splitSeat < 0 ? 0.25f : options_.splitSeat == 0 ? kSplitCountY1 : kSplitCountY2;
        window_.setRect("COUNTDOWN1", 0.5f - countSize_ / 2, y - countSize_ / 2, countSize_, countSize_);
        if (countSize_ > kCountGone) countShown_ = false;
    }
    window_.setVisible("COUNTDOWN1", countShown_);

    // Wrong way: fades in and out over a second.
    wrongWay_ = std::clamp(wrongWay_ + (race.wrongWay() ? seconds : -seconds), 0.0f, 1.0f);
    window_.setAlpha("WRONGWAY1", wrongWay_);
    window_.setVisible("WRONGWAY1", wrongWay_ > 0.0f);

    // "Behind you": a triangle for each car close behind, in its colour.
    // (Hidden in cruise races, which have no such window.)
    const std::vector<AiDriver::Neighbour> around = session.neighbours(player);
    const auto raceDistance = [&](int index) {
        // : on a point-to-point route, a car before the start or
        // past the finish counts as at 0.
        const RaceProgress& r = session.car(index).race;
        const ProgressLine& line = session.progressLine();
        if (line.pointToPoint() && (r.next() == 0 || r.next() > line.finish() || r.laps() == 0)) return 0.0f;
        return r.raceDistance();
    };
    for (int i = 0; i < kRivals && options_.splitSeat < 0; ++i) {
        const std::string id = "RIVAL" + std::to_string(i);
        bool shown = false;
        if (size_t(i) < around.size()) {
            const AiDriver::Neighbour& n = around[size_t(i)];
            const float side = n.local.x, along = n.local.z;
            if (std::fabs(side) < kRivalRange && along < -kRivalNear && along > -kRivalRange &&
                raceDistance(n.car) < raceDistance(player)) {
                shown = true;
                const float offset = std::min(std::fabs(side), kRivalSide) / kRivalSide * kRivalSpread;
                const float x = (side <= 0.0f ? 0.5f - offset : 0.5f + offset) - kRivalWidth * 0.5f;
                window_.setRect(id, x, kRivalY, kRivalWidth, kRivalHeight);
                float colour[4] = {1, 1, 1, 1};
                if (size_t(n.car) < carColours_.size()) {
                    std::copy(carColours_[size_t(n.car)].begin(), carColours_[size_t(n.car)].end(), colour);
                }
                window_.setColour(id, colour);
                window_.setAlpha(id, std::clamp(kRivalAlpha + along / kRivalRange, 0.0f, 1.0f));
            }
        }
        window_.setVisible(id, shown);
    }

    // Messages last their time (2 s for most).
    if (messageLeft_ > 0.0f) {
        messageLeft_ -= seconds;
        if (messageLeft_ <= 0.0f) window_.setText("MSG1", "");
    }
    if (messageLeft_ <= 0.0f && !queued_.empty()) {
        const Queued q = queued_.front();
        queued_.erase(queued_.begin());
        message(q.text, q.seconds, q.coloured ? q.colour.data() : nullptr);
    }

    splitTexts(session, player, seconds);
    drivingAids(session, player, seconds);

    // Split screen: the player's WINNER box over their half once they
    // finish, whatever the place (its caption the .ui's). How it moves
    // there is open (docs/formats/split-screen.md): it appears.
    if (options_.splitSeat >= 0 && me.finished && !winnerShown_) {
        winnerShown_ = true;
        window_.setRect("WINNERBOX1", 0.0f, options_.splitSeat == 0 ? 0.0f : kSplitLowerY, 1.0f, kSplitHalf);
        window_.setVisible("WINNERBOX1", true);
        window_.setVisible("WINNER1", true);
    }
}

std::string SeatWindow::seatId(const std::string& id) {
    // Player 1's numbered ids end in 1 (SPEED1, MSG1; not RIVAL10 or
    // DPADCONTROL01); a few have no number.
    if (id == "NOSBG" || id == "CURVEWARNING" || id == "LAPSTXT" || id == "NEWBOX" || id == "CURRENT") {
        return id + "2";
    }
    if (id.size() >= 2 && id.back() == '1' && !std::isdigit(static_cast<unsigned char>(id[id.size() - 2]))) {
        return id.substr(0, id.size() - 1) + "2";
    }
    return id;
}

void RaceHud::respect(RespectFeed& feed, float seconds) {
    // docs/formats/race-hud.md, "Respect": the estimate, "+n" above 0,
    // green from 0 up and red below; a change blinks it (5 Hz) for 2 s with
    // RESPECT over it fading out in the last second.
    static constexpr float kGreen[4] = {0x28 / 255.0f, 1, 0x28 / 255.0f, 1};
    static constexpr float kRed[4] = {1, 0x28 / 255.0f, 0x28 / 255.0f, 1};
    static constexpr float kMessageGreen[4] = {0x32 / 255.0f, 1, 0x32 / 255.0f, 1};
    static constexpr float kMessageRed[4] = {1, 0x32 / 255.0f, 0x32 / 255.0f, 1};
    const Accessibility& a = accessibility();
    constexpr float kFlash = 2.0f, kBlink = 0.2f, kRespectMessage = 1.0f;
    if (feed.numberShown()) {
        const int v = feed.estimate();
        window_.setText("RESPECT", v > 0 ? "+" + std::to_string(v) : std::to_string(v));
        window_.setTextColour("RESPECT",
                              (v >= 0 ? a.colour(Signal::Good, kGreen) : a.colour(Signal::Bad, kRed)).data());
        bool visible = true;
        if (v != respectShown_) {
            respectShown_ = v;
            respectFlash_ = kFlash;
        }
        if (respectFlash_ > 0.0f) {
            respectFlash_ -= seconds;
            respectBlink_ += seconds;
            if (respectBlink_ > kBlink) respectBlink_ -= kBlink;
            visible = respectBlink_ <= kBlink / 2;
        }
        window_.setVisible("RESPECT", visible);
        window_.setVisible("RESPECT_ICON", visible);
        window_.setVisible("RESPECT_TEXT", respectFlash_ > 0.0f);
        if (respectFlash_ > 0.0f) window_.setAlpha("RESPECT_TEXT", std::min(respectFlash_, 1.0f));
    }
    for (const RespectFeed::Message& m : feed.takeMessages()) {
        if (m.clear) clearMessages();
        queue(m.text, kRespectMessage,
              (m.good ? a.colour(Signal::Good, kMessageGreen) : a.colour(Signal::Bad, kMessageRed)).data());
    }
}

void RaceHud::splitTexts(const RaceSession& session, int player, float seconds) {
    // At a split, or a timed lap: the time against the best there, red when
    // slower, green when faster, for 2 s; at a split, the gap to the car
    // ahead, and when a car behind comes through, its gap, for 3 s each.
    const RaceSession::Car& me = session.car(player);
    const auto show = [&](const char* id, const std::string& s, const float rgba[4], float& left, float time) {
        window_.setText(id, s);
        window_.setTextColour(id, rgba);
        window_.setAlpha(id, 1.0f);
        left = time;
    };
    const float white[4] = {1, 1, 1, 1};
    if (me.splits != splitsSeen_) {
        splitsSeen_ = me.splits;
        if (options_.splits && me.splitDelta != 0.0f) {
            const auto slower = accessibility().colour(Signal::Bad, 0xffff5050);
            const auto faster = accessibility().colour(Signal::Good, 0xff50ff50);
            show("SPLIT1",
                 text(kTextSplit) + " " + (me.splitDelta < 0.0f ? "-" : "+") + formatRaceTime(std::fabs(me.splitDelta)),
                 (me.splitDelta > 0.0f ? slower : faster).data(), splitLeft_, kSplitTime);
        }
    }
    if (me.gapsAhead != aheadSeen_) {
        aheadSeen_ = me.gapsAhead;
        if (me.gapAhead > 0.0f) {
            show("CARAHEAD", text(kTextCarAhead) + " " + formatRaceTime(me.gapAhead), white, aheadLeft_, kGapTime);
        }
    }
    if (me.gapsBehind != behindSeen_) {
        behindSeen_ = me.gapsBehind;
        if (me.gapBehind != 0.0f) {
            show("CARBEHIND", text(kTextCarBehind) + " " + formatRaceTime(me.gapBehind), white, behindLeft_, kGapTime);
        }
    }
    // Each fades over its last second, then goes.
    const std::pair<const char*, float*> texts[] = {
        {"SPLIT1", &splitLeft_}, {"CARAHEAD", &aheadLeft_}, {"CARBEHIND", &behindLeft_}};
    for (const auto& [id, left] : texts) {
        if (*left <= 0.0f) continue;
        *left -= seconds;
        if (*left <= 0.0f) {
            window_.setText(id, "");
        } else if (*left < 1.0f) {
            window_.setAlpha(id, *left);
        }
    }
}

void RaceHud::drivingAids(const RaceSession& session, int player, float seconds) {
    // The aids of this HUD's player (split screen: player 2's half, their own car's bends).
    const int seat = std::max(options_.splitSeat, 0);
    // docs/formats/race-hud.md, "Driving aids". Off: no text, no arrow.
    if (!options_.aids) {
        window_.setText("DRIVERAID1", "");
        window_.setVisible("CURVEWARNING", false);
        return;
    }
    if (!options_.aidArrow) return;  // sprints: neither

    // The arrow fades out over its last half second.
    if (arrowTimer_ > 0.0f) {
        arrowTimer_ -= seconds;
        if (arrowTimer_ < kArrowAlpha) arrowAlpha_ = arrowTimer_;
        if (arrowTimer_ < 0.0f) {
            window_.setVisible("CURVEWARNING", false);
            arrowTimer_ = arrowAlpha_ = 0.0f;
        }
    }
    arrowAlpha_ = std::clamp(arrowAlpha_, 0.0f, kArrowAlpha);
    window_.setAlpha("CURVEWARNING", arrowAlpha_);

    const RaceProgress& race = session.car(player).race;
    if (race.wrongWay()) {  // no text, no new arrow
        window_.setAlpha("DRIVERAID1", 0.0f);
        return;
    }

    // "SLOW DOWN" over the speed the line ahead allows, shading from white
    // to red; "BRAKE NOW!" over 28.5 m/s too fast, flashing white every
    // other game frame (on the game's 60 Hz clock), kept until the text has
    // faded out.
    if (options_.aidText) {
        const float speed = session.car(player).vehicle->forwardSpeed();
        float over = speed - session.advisorySpeed(seat);
        float colour[4] = {1, 1, 1, 1};
        if (speed > kAidMinSpeed && over > 0.0f) {
            over = std::min(over, kAidRange);
            aidFade_ += kAidFadeIn * seconds;
            if (over > kBrakeNow) {
                window_.setText("DRIVERAID1", text(kTextBrakeNow));
                brakeNow_ = true;
            } else if (!brakeNow_) {
                window_.setText("DRIVERAID1", text(kTextSlowDown));
            }
            const float shade = std::round(over / kAidRange * 255.0f) / 255.0f;
            const auto bad = accessibility().colour(Signal::Bad, 0xffff0000);
            for (size_t i = 0; i < 3; ++i) colour[i] = 1.0f - shade * (1.0f - bad[i]);
            if (brakeNow_) {
                aidFlashClock_ += seconds;
                while (aidFlashClock_ >= kAidFlashStep) {
                    aidFlashClock_ -= kAidFlashStep;
                    aidFlash_ = !aidFlash_;
                }
                if (aidFlash_) colour[0] = colour[1] = colour[2] = 1.0f;
            }
        } else {
            aidFade_ -= kAidFadeOut * seconds;
        }
        aidFade_ = std::clamp(aidFade_, 0.0f, 1.0f);
        if (aidFade_ == 0.0f) brakeNow_ = false;
        window_.setTextColour("DRIVERAID1", colour);
        window_.setAlpha("DRIVERAID1", aidFade_);
    }

    // The arrow: green, yellow or red by the bend's size, pointing its way
    // (the textures point right; left turns mirror them), at half alpha.
    const int type = session.cornerWarning(seat);
    if (type != 0) {
        const int size = (type - 1) % 3;
        const bool left = type > 3;
        window_.setTexture("CURVEWARNING", size == 0 ? "ui_arrow01" : "ui_arrow02");
        window_.setColour("CURVEWARNING", accessibility().colour(kArrowSignals[size], kArrowColours[size]).data());
        window_.setUVs("CURVEWARNING", left ? 1.0f : 0.0f, left ? 0.0f : 1.0f, 0.0f, 1.0f);
        arrowTimer_ = arrowAlpha_ = kArrowAlpha;
        window_.setAlpha("CURVEWARNING", arrowAlpha_);
        window_.setVisible("CURVEWARNING", true);
    }
}

} // namespace game

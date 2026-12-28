#include "career_gridwalk.h"

#include "assets/frontend/languages.h"
#include "career_text.h"
#include "core/text.h"
#include "game/career/career_race.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace engstrom {

namespace {

using game::career::EventType;

constexpr int kSlots = 6;

// docs/formats/career.md, "The grid walk": each slot's car, still to turn
// from yaw 2.356 at 0.5 rad a second, seen from (0, 110, -560) at zoom 0.9,
// with no disc (the game's angles, negated: play::TurntableView::Style).
play::TurntableView::Style slotStyle() {
    play::TurntableView::Style s;
    s.startYaw = -2.35575f;
    s.spin = -0.5f;
    s.eye = {0, 110, -560};
    s.zoom = 0.9f;
    s.mirror = false;
    s.disc = false;
    s.neon = false;
    return s;
}

} // namespace

CareerGridWalk::CareerGridWalk(gfx::Device& device, std::string gameDir, const std::vector<std::string>& strings,
                               bool widescreen)
    : device_(device), gameDir_(std::move(gameDir)), strings_(strings), widescreen_(widescreen) {}

CareerGridWalk::~CareerGridWalk() = default;

std::string CareerGridWalk::line(int n) const {
    return n >= 0 && size_t(n) < strings_.size() ? strings_[size_t(n)] : std::string();
}

game::career::CarRecord CareerGridWalk::carOf(const game::career::Meeting::GridEntry& g) const {
    const game::career::CareerState& s = career_->state();
    if (g.crew == 0 && g.car >= 0 && g.car < int(s.garage.size())) return s.garage[size_t(g.car)];
    return career_->crewCarDressed(g.crew, g.car);
}

void CareerGridWalk::open(play::FrontEndWindow& w, game::career::Career& career, game::career::Meeting& meeting,
                          const std::string& race) {
    career_ = &career;
    meeting_ = &meeting;
    scene::UiScreen& s = w.screen();
    const game::career::CareerData& d = career.data();
    const game::career::CareerState& st = career.state();
    const game::career::Event& e = meeting.event();
    const auto& grid = meeting.grid();

    // The ticker: type, laps (a circuit), format, three spaces apart.
    std::string info = line(140 + e.race.type) + "   ";
    if (game::career::isElimination(career, e))
        info = assets::portText("elimination.menu") + "   ";
    else if (game::career::isChampionship(career, e))
        info = assets::portText("championship.menu") + " " +
               (race.empty() ? "1/" + std::to_string(game::career::championshipRaces(career, e)) : race) + "   ";
    else if (e.race.type == int(EventType::Circuit))
        info += line(174) + " " + std::to_string(e.race.laps) + "   ";
    info += line(491 + std::clamp<int>(e.race.driversPerCrew, 1, 3));
    s.setText("RACEINFO", info);
    s.setText("BACK_TEXT", line(1724));
    s.setText("CASH", careerMoney(st.player.money));

    focus_ = std::make_unique<frontend::ButtonFocus>(s.window());
    for (int slot = 0; slot < kSlots; ++slot) {
        const std::string n = std::to_string(slot + 1);
        const bool on = slot < int(grid.size());
        s.setVisible("PS2_CAR" + n, false);
        s.setVisible(n + "LOGO", on);
        s.setText(n + "INFO", "");
        s.setText(n + "INFO2", "");
        s.setVisible("CAR3D" + n, on);
        s.setVisible("BPH" + n, on);
        if (!on) {
            views_[size_t(slot)].reset();
            for (const std::string& id :
                 {"RECOVERY" + n, "ABILITY" + n + "T", "RECOVER" + n, "ABILITY" + n, std::string("BOX0") + n, n}) {
                s.setVisible(id, false);
            }
            focus_->setHidden(n, true);
            continue;
        }
        const game::career::Meeting::GridEntry& g = grid[size_t(slot)];
        s.setTexture(n + "LOGO", career.crewLogo(g.crew));
        const game::career::CarRecord& car = carOf(g);
        const game::career::CareerCar& info = d.cars[size_t(g.carTable)];
        s.setText(n + "INFO", g.name + " - " + (info.def ? info.def->displayName : info.id));
        s.setText("BPH" + n, core::withThousands(int(car.bhp)) + line(484));
        // The car on its turntable, in its crew's look.
        if (!views_[size_t(slot)])
            views_[size_t(slot)] = std::make_unique<play::TurntableView>(device_, gameDir_, widescreen_, slotStyle());
        play::TurntableView* view = views_[size_t(slot)].get();
        view->restart();
        view->show(info.id, game::career::recordLook(car, d));
        // Looked up as it draws: releaseViews() may have let it go.
        s.setView("CAR3D" + n, [this, slot](gfx::Device& dev, const scene::UiScreen::ViewRect& r) {
            if (const auto& v = views_[size_t(slot)]) v->draw(dev, r);
        });
        // The meters: every slot but the player's own (its box and button
        // stay).
        const bool player = g.crew == 0 && g.member == 0;
        for (const std::string& id : {"RECOVERY" + n, "ABILITY" + n + "T", "RECOVER" + n, "ABILITY" + n})
            s.setVisible(id, !player);
        s.setVisible(std::string("BOX0") + n, true);
        s.setVisible(n, true);
        focus_->setHidden(n, false);
        float skill = 0, aggression = 0;
        if (g.crew == 0) {
            const int mate = st.player.mates[size_t(std::clamp(g.member, 0, 3))];
            skill = st.mates[size_t(mate)].ability;
            aggression = st.mates[size_t(mate)].recover;
        } else {
            const auto& members = d.crews[size_t(g.crew)].file.members;
            if (g.member < int(members.size())) {
                skill = members[size_t(g.member)].skill;
                aggression = members[size_t(g.member)].aggression;
            }
        }
        s.setValue("ABILITY" + n, skill * 0.01f);
        s.setValue("RECOVER" + n, aggression * 0.01f);
    }
    for (int k = 1; k <= kSlots; ++k) s.setVisible("SELECT" + std::to_string(k), false);
    s.setText("BET", line(meeting.playerDrives() ? 1937 : 1936));
    choosing_ = false;
    refresh(w);
    showButtons(w, true);
}

void CareerGridWalk::focusStart(play::FrontEndWindow& w) {
    if (!focus_ || choosing_) return;
    focus_->focus("GO");
    for (const std::string& id : focus_->buttons()) w.screen().setHighlighted(id, focus_->focused(id));
}

void CareerGridWalk::close() {
    // The cars' views stay until the next grid walk replaces them: the
    // window may still be drawn while it goes.
    focus_.reset();
}

void CareerGridWalk::releaseViews() {
    for (auto& v : views_) v.reset();
}

bool CareerGridWalk::canBet(int slot, bool afford) {
    // docs/formats/career.md, "The grid walk": a slot that can take a bet now.
    const auto& grid = meeting_->grid();
    if (slot >= int(grid.size())) return false;
    const game::career::Meeting::GridEntry& g = grid[size_t(slot)];
    if (g.member != 0) return false;
    const game::career::Event& e = meeting_->event();
    game::career::SideBet& bet = meeting_->sideBet();
    if (meeting_->watching()) return meeting_->stakes()[size_t(g.crew)] == 0;
    if (e.hostChallenge || e.pinkSlip || bet.rivalChallenged || g.crew == 0 || bet.asked[size_t(g.crew)] || bet.agreed)
        return false;
    if (!afford) return true;
    // The crew's offers as they stand: its middle one under the money.
    game::career::SideBet offers;
    offers.buildOffers(*career_, g.crew);
    return offers.offers.size() > 3 && offers.offers[3].amount < career_->state().player.money;
}

void CareerGridWalk::refresh(play::FrontEndWindow& w) {
    scene::UiScreen& s = w.screen();
    const auto& grid = meeting_->grid();
    const game::career::SideBet& bet = meeting_->sideBet();
    betSlots_.clear();
    for (int slot = 0; slot < kSlots; ++slot) {
        const std::string n = std::to_string(slot + 1);
        s.setVisible("BET" + n, false);
        if (slot >= int(grid.size())) continue;
        const game::career::Meeting::GridEntry& g = grid[size_t(slot)];
        std::string info2;
        if (g.member == 0 && meeting_->watching()) {
            const auto& o = meeting_->odds()[size_t(g.crew)];
            info2 = std::to_string(o.num) + ":" + std::to_string(o.den);
            const int stake = meeting_->stakes()[size_t(g.crew)];
            if (stake > 0) info2 += " ($" + core::withThousands(stake) + ")";
        } else if (g.member == 0 && bet.agreed && g.crew == bet.rival) {
            info2 = careerMoney(int(bet.stake));
        }
        s.setText(n + "INFO2", info2);
        if (canBet(slot)) betSlots_.push_back(slot);
    }
    s.setText("CASH", careerMoney(career_->state().player.money));
}

void CareerGridWalk::showButtons(play::FrontEndWindow& w, bool on) {
    // START RACE and the bet button; the bet button only when a slot can
    // take a bet (then it has the focus), else START RACE alone, moved.
    scene::UiScreen& s = w.screen();
    const bool bet = on && !betSlots_.empty();
    s.setVisible("GO", on);
    s.setVisible("BET", bet);
    focus_->setHidden("GO", !on);
    focus_->setHidden("BET", !bet);
    if (on) focus_->focus(bet ? "BET" : "GO");
    // Open: whether the game's move of START RACE (to x 0.3125) shows.
    s.setText("BACK_TEXT", line(on ? 1724 : 1953));
    for (const std::string& id : focus_->buttons()) s.setHighlighted(id, focus_->focused(id));
}

int CareerGridWalk::leaveLine() const {
    if (!meeting_) return 0;
    if (meeting_->playerDrives()) return 89;
    const auto& st = meeting_->stakes();
    if (meeting_->watching() && std::any_of(st.begin(), st.end(), [](int v) { return v > 0; })) return 90;
    return 0;
}

CareerGridWalk::Choice CareerGridWalk::step(play::FrontEndWindow& w, frontend::UiCode code,
                                            frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    if (!focus_ || !meeting_) return Choice::None;
    // No input until every car is in (the views load at once here).
    if (code == C::Back) {
        sounds.play("CLICK");
        if (choosing_) {
            choosing_ = false;
            showButtons(w, true);
            return Choice::None;
        }
        return Choice::Leave;
    }
    if (focus_->step(code)) {
        sounds.play("SELECT");
        for (const std::string& id : focus_->buttons()) w.screen().setHighlighted(id, focus_->focused(id));
        return Choice::None;
    }
    if (code != C::Select) return Choice::None;
    const std::string f = focus_->focused();
    if (core::toLower(f) == "bet") {
        sounds.play("CLICK");
        choosing_ = true;
        showButtons(w, false);
        // The first slot that can take a bet (the game: slot 1).
        focus_->focus(betSlots_.empty() ? "1" : std::to_string(betSlots_.front() + 1));
        for (const std::string& id : focus_->buttons()) w.screen().setHighlighted(id, focus_->focused(id));
        return Choice::None;
    }
    if (core::toLower(f) == "go") {
        sounds.play("CLICK");
        game::career::SideBet& bet = meeting_->sideBet();
        const game::career::Event& e = meeting_->event();
        const auto& grid = meeting_->grid();
        if (meeting_->playerDrives() && e.pinkSlip) {
            // A pink slip: the first rival crew on the grid.
            for (const auto& g : grid) {
                if (g.crew == 0) continue;
                bet.begin(*career_, g.crew, game::career::SideBet::By::PinkSlip);
                break;
            }
            return Choice::Challenge;
        }
        if (meeting_->playerDrives() && !bet.agreed && !bet.rivalChallenged && !e.hostChallenge &&
            career_->random().unit() < 0.333f) {
            // A leader may challenge the player: up to 10 tries.
            const game::career::CareerState& st = career_->state();
            for (int t = 0; t < 10 && !grid.empty(); ++t) {
                const int crew = grid[size_t(career_->random().below(int(grid.size())))].crew;
                if (crew == 0 || bet.asked[size_t(crew)] || !st.crews[size_t(crew)].rights[1]) continue;
                if (!(2.0f * st.crews[size_t(crew)].sideBetStake < float(st.player.money))) continue;
                bet.begin(*career_, crew, game::career::SideBet::By::Rival);
                return Choice::Challenge;
            }
        }
        return Choice::Race;
    }
    // A slot.
    const int slot = std::atoi(f.c_str()) - 1;
    if (slot < 0 || slot >= int(meeting_->grid().size())) return Choice::None;
    // (The slot takes the bet whatever the money: a crew the player cannot
    // afford counts as asked and nothing opens.)
    if (!canBet(slot, false)) {
        sounds.play("NO");
        return Choice::None;
    }
    sounds.play("CLICK");
    chosenCrew_ = meeting_->grid()[size_t(slot)].crew;
    if (meeting_->watching()) return Choice::Watch;
    game::career::SideBet& bet = meeting_->sideBet();
    bet.begin(*career_, chosenCrew_, game::career::SideBet::By::Player);
    // Its middle offer under the money opens the scene; else the crew only
    // counts as asked.
    if (bet.offers.size() > 3 && bet.offers[3].amount < career_->state().player.money) return Choice::Bet;
    refresh(w);
    return Choice::None;
}

void CareerGridWalk::animate(play::FrontEndWindow& w, float seconds) {
    scene::UiScreen& s = w.screen();
    for (auto& v : views_) {
        if (v) v->step(seconds);
    }
    // BET blinks: 0.75 s on, 0.25 s off.
    blink_ += seconds;
    if (blink_ > 1.0f) blink_ -= 1.0f;
    for (int slot : betSlots_) s.setVisible("BET" + std::to_string(slot + 1), blink_ <= 0.75f);
    // The focused slot's frame pulses: alpha |a|, a from 1 down to -1 in 0.5 s.
    pulse_ -= 4.0f * seconds;
    if (pulse_ < -1.0f) pulse_ = 1.0f;
    const int focused = focus_ ? std::atoi(focus_->focused().c_str()) : 0;
    for (int k = 1; k <= kSlots; ++k) {
        const std::string id = "SELECT" + std::to_string(k);
        s.setVisible(id, k == focused);
        if (k == focused) s.setAlpha(id, std::fabs(pulse_));
    }
}

// --- The betting slip -----------------------------------------------------------------

void CareerGridWalk::openSlip(play::FrontEndWindow& w) {
    // docs/formats/career.md, "Watching".
    if (!meeting_ || !career_) return;  // (the window opened by itself: --first)
    slipStake_ = meeting_->stakes()[size_t(chosenCrew_)];
    slipMoney_ = career_->state().player.money;
    repeatTimer_ = 0;
    repeatInterval_ = 0.2f;
    showSlip(w);
}

void CareerGridWalk::showSlip(play::FrontEndWindow& w) {
    scene::UiScreen& s = w.screen();
    const auto& o = meeting_->odds()[size_t(chosenCrew_)];
    s.setText("ODDS", line(166) + " " + std::to_string(o.num) + ":" + std::to_string(o.den));
    s.setText("CASH", line(155) + " " + careerMoney(career_->state().player.money));
    s.setText("AMOUNT", line(1929) + " " + careerMoney(slipStake_));
    const int win = o.den != 0 ? int(float(slipStake_) * float(o.num) / float(o.den)) : 0;
    s.setText("WINNINGS", line(1558) + " $" + core::withThousands(win));
}

CareerGridWalk::SlipChoice CareerGridWalk::stepSlip(play::FrontEndWindow& w, frontend::UiCode code,
                                                    const frontend::UiKeys& held, float seconds,
                                                    frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    if (code == C::Back) {
        sounds.play("CLICK");
        return SlipChoice::Back;
    }
    if (code == C::Select) {
        sounds.play("CLICK");
        return SlipChoice::Ask;
    }
    // UP / RIGHT raise, DOWN / LEFT lower; held, again every interval, the
    // interval 10 % shorter each time.
    const bool raise = held.up || held.right, lower = held.down || held.left;
    if (!raise && !lower) {
        repeatTimer_ = 0;
        repeatInterval_ = 0.2f;
        return SlipChoice::None;
    }
    repeatTimer_ -= seconds;
    if (repeatTimer_ > 0) return SlipChoice::None;
    repeatInterval_ *= 0.9f;
    repeatTimer_ = repeatInterval_;
    const auto step = [](int v, bool up) {
        // 1, 10 from 10, 100 from 100, 1000 from 1000, 5000 from 25000
        // (lowering: from just above each).
        const auto at = [&](int edge) { return up ? v >= edge : v > edge; };
        return at(25000) ? 5000 : at(1000) ? 1000 : at(100) ? 100 : at(10) ? 10 : 1;
    };
    if (raise) {
        const int by = step(slipStake_, true);
        if (slipStake_ < 500000 && slipMoney_ > by) {
            slipStake_ += by;
            slipMoney_ -= by;
        } else {
            sounds.play("NO");
        }
    } else {
        const int by = step(slipStake_, false);
        if (slipStake_ > 0) {
            slipStake_ = std::max(0, slipStake_ - by);
            slipMoney_ += by;
        } else {
            sounds.play("NO");
        }
    }
    showSlip(w);
    return SlipChoice::None;
}

void CareerGridWalk::placeSlip() {
    // YES: the stake taken from the money.
    const int was = meeting_->stakes()[size_t(chosenCrew_)];
    meeting_->stakes()[size_t(chosenCrew_)] = slipStake_;
    career_->addMoney(was - slipStake_);
}

} // namespace engstrom

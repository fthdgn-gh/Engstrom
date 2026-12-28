#include "career_bets.h"

#include "game/career/career_cars.h"
#include "game/career/career_meeting.h"
#include "game/career/career_phone.h"

#include <algorithm>
#include <cmath>

namespace game::career {

namespace {

constexpr std::array<float, 7> kOfferChances = {0.3f, 0.6f, 0.9f, 1.0f, 0.9f, 0.6f, 0.3f};
const char* const kLeaders[kCrews] = {"", "TK", "Biggi", "Sue", "Maria", "Jack", "Melody", "Poppa", "Carlos"};

// The game texts of the menus and the respect popups.
constexpr int kAcceptBet = 530, kDeclineBet = 531, kLowerBet = 529, kRaiseBet = 528, kCheckCar = 107;
constexpr int kYes = 105, kBackOut = 422;
constexpr int kAnnoyed = 439, kWaitedTooLong = 440, kPleased = 441, kImpressed = 442, kImpressedMore = 443,
              kLaughs = 444;

// The impatient clips go 2, 1, 3, 2 ... across scenes (the game keeps the
// count for the whole run).
int impatientCount = 1;

} // namespace

// --- The bet -------------------------------------------------------------------------

void SideBet::buildOffers(const Career& career, int crew) {
    // docs/formats/career.md, "Side bets": the base is the crew's side-bet
    // stake, 2000 in the intro.
    base = career.state().player.introPending ? 2000.0f : career.state().crews[size_t(crew)].sideBetStake;
    offers.clear();
    for (size_t j = 0; j < kOfferChances.size(); ++j) {
        const int amount = int((0.4f + 0.2f * float(j)) * base);
        offers.push_back({amount - amount % 100, kOfferChances[j]});
    }
}

void SideBet::begin(const Career& career, int crew, By who) {
    rival = crew;
    by = who;
    pinkSlip = who == By::PinkSlip;
    if (who == By::Rival) rivalChallenged = true;
    buildOffers(career, crew);
    asked[size_t(crew)] = true;
    stake = 0;
}

// --- The scene -----------------------------------------------------------------------

BetTalk::BetTalk(Career& career, Meeting& meeting)
    : career_(career), meeting_(meeting), step_(meeting.sideBet().pinkSlip ? Step::PinkMenu : Step::Greeting) {
    carsShown_ = bet().pinkSlip;
}

SideBet& BetTalk::bet() const {
    return meeting_.sideBet();
}

std::string BetTalk::folder() const {
    const std::string leader = kLeaders[std::clamp(bet().rival, 0, kCrews - 1)];
    return leader + "\\" + leader;
}

std::string BetTalk::pick3(const char* kind) {
    // `rand() % 3` picks variant 1, 2 or 3.
    return std::string(kind) + std::to_string(career_.random().below(3) + 1);
}

int BetTalk::shownStake() const {
    const SideBet& b = bet();
    if (b.agreed) return int(b.stake);
    if (chosen_.kind == Item::Kind::Offer) return chosen_.amount;
    if (b.by != SideBet::By::Rival) return 0;
    const int base = int(b.base);
    return lowered_ ? base / 2 : raised_ ? 2 * base : base;
}

void BetTalk::respect(int amount, int line) {
    // At once, never below 0, with its popup.
    amount = career_.data().options.respect(amount);
    career_.changeRespect(bet().rival, amount);
    popups_.push_back({bet().rival, amount, line});
}

void BetTalk::agree(int stake) {
    // The stake is paid now; the leader becomes a phone contact.
    SideBet& b = bet();
    b.agreed = true;
    b.stake = float(stake);
    career_.addMoney(-stake);
    const CareerData& d = career_.data();
    const auto& members = d.crews[size_t(b.rival)].file.members;
    const std::string name =
        (members.empty() ? std::string() : members[0].shortName) + " (" + d.crewNames[size_t(b.rival)] + ")";
    if (addPhoneContact(career_.state(), 0, name, b.rival)) {
        contact_ = true;
        contactName_ = members.empty() ? std::string() : members[0].name;
    }
}

void BetTalk::buildRivalMenu() {
    menu_.clear();
    menu_.push_back({Item::Kind::Accept, kAcceptBet});
    if (!career_.state().player.introPending) menu_.push_back({Item::Kind::Decline, kDeclineBet});
    if (!lowered_ && !raised_ && !raiseRefused_ && !lowerRefused_) {
        menu_.push_back({Item::Kind::Lower, kLowerBet});
        menu_.push_back({Item::Kind::Raise, kRaiseBet});
    }
    if (!checkedCar_ && career_.state().player.money > checkCarPrice())
        menu_.push_back({Item::Kind::CheckCar, kCheckCar, checkCarPrice()});
}

void BetTalk::buildPlayerMenu() {
    menu_.clear();
    menu_.push_back({Item::Kind::BackOut, kBackOut});
    const SideBet& b = bet();
    for (size_t j = 0; j < b.offers.size(); ++j) {
        if (b.offers[j].amount < career_.state().player.money)
            menu_.push_back({Item::Kind::Offer, 0, b.offers[j].amount, int(j)});
    }
}

std::string BetTalk::idleClip() {
    // Nine idle clips by `rand() % 100`, then an impatient one.
    if (++idleClips_ < 10) {
        const int r = career_.random().below(100);
        if (r < 20) return "_WAITCYCLE1";
        if (r < 40) return "_WAITCYCLE2";
        if (r < 60) return "_WAITCYCLE3";
        if (r < 75) return "_COUGH1";
        if (r < 85) return "_YAWN1";
        return career_.state().player.introPending ? "_COUGH1" : "_SIGH1";
    }
    idleClips_ = 0;
    const int k = impatientCount;
    impatientCount = (impatientCount + 1) % 4;
    return k == 2 ? "_IMPATIENT1" : k == 3 ? "_IMPATIENT3" : "_IMPATIENT2";
}

std::string BetTalk::advance() {
    SideBet& b = bet();
    CareerState& s = career_.state();
    switch (step_) {
        case Step::Greeting: {
            step_ = Step::CarComment;
            const int last = s.crews[size_t(b.rival)].wonLastSideBet;
            if (last == -1) return s.player.introPending ? "_CHALLENGE_INTRO1" : "_GREETING1";
            return pick3(last == 1 ? "_GREETING_WON_LAST" : "_GREETING_LOST_LAST");
        }
        case Step::CarComment: {
            // The two cars by power: the player's more than 20 bhp over the
            // leader's (NEG), under (POS), else NEUTRAL.
            carsShown_ = true;
            step_ = Step::Suggest;
            float mine = 0, theirs = 0;
            for (const Meeting::GridEntry& g : meeting_.grid()) {
                if (g.member != 0) continue;
                if (g.crew == 0 && g.car < int(s.garage.size())) mine = s.garage[size_t(g.car)].bhp;
                if (g.crew == b.rival) theirs = career_.crewCarRecord(g.crew, g.car).bhp;
            }
            const float d = mine - theirs;
            return pick3(d > 20.0f ? "_COMMENT_CAR_NEG" : d < -20.0f ? "_COMMENT_CAR_POS" : "_COMMENT_CAR_NEUTRAL");
        }
        case Step::Suggest:
            if (b.by == SideBet::By::Player) {
                step_ = Step::PlayerMenu;
                return pick3("_HOW_MUCH");
            }
            step_ = Step::RivalMenu;
            return career_.random().next() & 1 ? "_SUGGEST_BET2" : "_SUGGEST_BET1";
        case Step::RivalMenu:
            buildRivalMenu();
            menuShown_ = true;
            step_ = Step::Idle;
            return "_WAITCYCLE1";
        case Step::PlayerMenu:
            buildPlayerMenu();
            menuShown_ = true;
            step_ = Step::Idle;
            return "_WAITCYCLE1";
        case Step::PinkMenu: {
            menu_ = {{Item::Kind::Yes, kYes}, {Item::Kind::BackOut, kBackOut}};
            menuShown_ = true;
            step_ = Step::Idle;
            // Open: two of the variants are chosen by protected code; the
            // port follows every other step's pattern.
            return pick3("_SUGGEST_PINKSLIP");
        }
        case Step::Idle:
            return idleClip();
        case Step::Judge: {
            // The player's offer: taken iff rand() / 32767 is below its chance.
            const SideBet::Offer offer = b.offers[size_t(chosen_.offer)];
            if (career_.random().unit() < offer.chance) {
                agree(offer.amount);
                step_ = Step::Autosave;
                return pick3("_ACCEPT_BET");
            }
            const bool low = chosen_.offer < int(b.offers.size()) / 2;
            if (low) {
                b.offers.erase(b.offers.begin(), b.offers.begin() + std::min<size_t>(4, b.offers.size()));
                b.offers.resize(std::min<size_t>(b.offers.size(), 3));
            } else {
                b.offers.resize(std::min<size_t>(b.offers.size(), 4));
            }
            chosen_ = Item{};
            if (tryLeft_) {
                tryLeft_ = false;
                respect(low ? -25 : 20, low ? kLaughs : kImpressed);
                step_ = Step::PlayerMenu;
                return pick3(low ? "_DECLINE_BET_LOW" : "_DECLINE_BET_HIGH");
            }
            respect(low ? -25 : -30, low ? kLaughs : kWaitedTooLong);
            step_ = Step::Refused;
            return pick3("_DECLINE_BET");
        }
        case Step::SeeBonnet:
            menu_.erase(std::remove_if(menu_.begin(), menu_.end(),
                                       [](const Item& i) { return i.kind == Item::Kind::CheckCar; }),
                        menu_.end());
            checkedCar_ = true;
            step_ = Step::CarStats;
            return pick3("_RESPONCE_SEE_BONNET");
        case Step::CarStats:
            carStats_ = true;
            step_ = Step::Okay;
            return "_WAITCYCLE1";
        case Step::Okay:
            career_.addMoney(-checkCarPrice());
            menuShown_ = true;
            step_ = Step::Idle;
            return pick3("_OKAY");
        case Step::Accept: {
            const std::string clip = pick3("_PLAYER_ACCEPT_CHALLENGE");
            if (!b.pinkSlip) {
                if (!lowered_) respect(20, kPleased);
                const int base = int(b.base);
                agree(lowered_ ? base / 2 : raised_ ? 2 * base : base);
            } else {
                // The player's car leaves the garage and the event closes
                // until the save is written.
                b.agreed = true;
                for (const Meeting::GridEntry& g : meeting_.grid()) {
                    if (g.crew != 0 || g.member != 0 || g.car >= int(s.garage.size())) continue;
                    staked_ = s.garage[size_t(g.car)];
                    s.garage.erase(s.garage.begin() + g.car);
                    carOut_ = true;
                    break;
                }
                meeting_.event().closed = 1;
                career_.garageChanged();
            }
            step_ = Step::Autosave;
            return clip;
        }
        case Step::Refuse:
            if (!raiseRefused_) respect(-35, kAnnoyed);
            step_ = Step::Refused;
            return pick3("_PLAYER_DECLINE_BET");
        case Step::Autosave:
            save_ = true;
            step_ = Step::Start;
            return {};
        case Step::Start:
            if (save_) return {};  // until saved
            end_ = End::Race;
            step_ = Step::Done;
            return {};
        case Step::Refused:
            end_ = b.pinkSlip ? End::EventClosed : End::Grid;
            if (b.pinkSlip) meeting_.event().closed = 1;
            step_ = Step::Done;
            return {};
        case Step::Raise:
            step_ = Step::RaiseJudged;
            return pick3("_THINKING");
        case Step::RaiseJudged: {
            // Accepted iff rand() % 18 < 2 crew + 4.
            menuShown_ = true;
            step_ = Step::Idle;
            if (career_.random().below(18) < 2 * b.rival + 4) {
                const std::string clip = pick3("_ACCEPT_BET");
                respect(10, kImpressed);
                raised_ = true;
                buildRivalMenu();
                return clip;
            }
            const std::string clip = pick3("_DECLINE_BET_HIGH");
            respect(30, kImpressedMore);
            raiseRefused_ = true;
            buildRivalMenu();
            return clip;
        }
        case Step::Lower:
            step_ = Step::LowerJudged;
            return pick3("_THINKING");
        case Step::LowerJudged: {
            // Accepted iff rand() % 18 > 2 crew + 4.
            menuShown_ = true;
            step_ = Step::Idle;
            if (career_.random().below(18) > 2 * b.rival + 4) {
                const std::string clip = pick3("_YES");
                lowered_ = true;
                buildRivalMenu();
                return clip;
            }
            const std::string clip = pick3("_DECLINE_BET_LOW");
            respect(-25, kLaughs);
            lowerRefused_ = true;
            buildRivalMenu();
            return clip;
        }
        case Step::Done:
            return {};
    }
    return {};
}

BetTalk::Ask BetTalk::choose(const Item& item) {
    if (step_ != Step::Idle) return Ask::None;
    chosen_ = item;
    switch (item.kind) {
        case Item::Kind::Accept:
            asked_ = Ask::PlaceBet;
            break;
        case Item::Kind::Yes:
            asked_ = Ask::PinkSlipWarning;
            break;
        case Item::Kind::Decline:
        case Item::Kind::BackOut:
            asked_ = Ask::Sure;
            break;
        case Item::Kind::Offer:
            asked_ = Ask::PlaceBet;
            break;
        case Item::Kind::CheckCar:
            menuShown_ = false;
            step_ = Step::SeeBonnet;
            return asked_ = Ask::None;
        case Item::Kind::Raise:
            menuShown_ = false;
            step_ = Step::Raise;
            return asked_ = Ask::None;
        case Item::Kind::Lower:
            menuShown_ = false;
            step_ = Step::Lower;
            return asked_ = Ask::None;
    }
    menuShown_ = false;
    return asked_;
}

BetTalk::Ask BetTalk::back() {
    if (end_ != End::None || step_ == Step::Done) return Ask::None;
    chosen_ = Item{Item::Kind::BackOut, kBackOut};
    asked_ = career_.state().player.introPending ? Ask::QuitCareer : Ask::Sure;
    return asked_;
}

void BetTalk::answer(bool yes) {
    const Ask asked = asked_;
    asked_ = Ask::None;
    if (!yes) {
        // The menu again (an own offer's amount forgotten).
        if (chosen_.kind == Item::Kind::Offer) chosen_ = Item{};
        menuShown_ = step_ == Step::Idle;
        return;
    }
    switch (asked) {
        case Ask::QuitCareer:
            end_ = End::Quit;
            step_ = Step::Done;
            return;
        case Ask::Sure:
            menuShown_ = false;
            step_ = Step::Refuse;
            return;
        case Ask::PlaceBet:
        case Ask::PinkSlipWarning:
            menuShown_ = false;
            step_ = chosen_.kind == Item::Kind::Offer ? Step::Judge : Step::Accept;
            return;
        case Ask::None:
            return;
    }
}

bool BetTalk::takeCarStats() {
    const bool v = carStats_;
    carStats_ = false;
    return v;
}

bool BetTalk::takeSave() {
    if (!save_ || saveTaken_) return false;
    saveTaken_ = true;
    return true;
}

void BetTalk::saved() {
    // A pink slip's car comes back as the garage's last, the event open
    // again.
    save_ = false;
    if (!carOut_) return;
    carOut_ = false;
    CareerState& s = career_.state();
    s.garage.push_back(staked_);
    meeting_.event().closed = 0;
    meeting_.playerCarMoved(int(s.garage.size()) - 1);
    career_.garageChanged();
}

bool BetTalk::takeNewContact(std::string& name) {
    if (!contact_) return false;
    contact_ = false;
    name = contactName_;
    return true;
}

// --- After the race ------------------------------------------------------------------

BetAftermath::BetAftermath(Career& career, Meeting& meeting) : career_(career), meeting_(meeting) {
    // A won side bet pays twice the stake (paid when agreed); each of the
    // player's race cars counts the stake as won.
    const SideBet& b = meeting.sideBet();
    CareerState& s = career.state();
    before_ = s.player.money;
    pot_ = 2 * int(b.stake);
    if (b.won && !b.pinkSlip) {
        career.addMoney(pot_);
        for (const Meeting::GridEntry& g : meeting.grid()) {
            if (g.crew != 0 || g.car >= int(s.garage.size())) continue;
            s.garage[size_t(g.car)].won += float(int(b.stake));
            s.player.carWinnings += int(b.stake);
        }
    }
}

bool BetAftermath::won() const {
    return meeting_.sideBet().won;
}

std::string BetAftermath::folder() const {
    const std::string leader = kLeaders[std::clamp(meeting_.sideBet().rival, 0, kCrews - 1)];
    return leader + "\\" + leader;
}

int BetAftermath::outcomeLine() const {
    const SideBet& b = meeting_.sideBet();
    return b.pinkSlip ? (b.won ? 427 : 428) : (b.won ? 425 : 426);
}

std::string BetAftermath::advance() {
    const SideBet& b = meeting_.sideBet();
    if (!reacted_) {
        // The leader's side: the player's win is the leader's loss.
        reacted_ = true;
        if (b.pinkSlip) return b.won ? "_LOSES_PINKSLIP1" : "_WIN_PINKSLIP1";
        return std::string(b.won ? "_LOSES_CASH" : "_WINS_CASH") + std::to_string(career_.random().below(3) + 1);
    }
    if (career_.state().player.introPending && !outro_) {
        outro_ = true;
        return "_CHALLENGE_OUTRO1";
    }
    const int r = career_.random().below(100);
    if (r < 20) return "_WAITCYCLE1";
    if (r < 40) return "_WAITCYCLE2";
    if (r < 60) return "_WAITCYCLE3";
    if (r < 75) return "_COUGH1";
    if (r < 85) return "_YAWN1";
    return career_.state().player.introPending ? "_COUGH1" : "_SIGH1";
}

int BetAftermath::introRepairBill() {
    CareerState& s = career_.state();
    if (!s.player.introPending || career_.introBillCharged || s.garage.empty()) return 0;
    const CarRecord& car = s.garage.front();
    const int bill = std::min(int(repairCost(car, career_.data(), bodyDamage(car))), 5000);
    if (bill < 10) return 0;
    career_.addMoney(-bill);
    career_.introBillCharged = true;
    return bill;
}

void BetAftermath::close() {
    SideBet& b = meeting_.sideBet();
    CareerState& s = career_.state();
    if (b.pinkSlip) {
        CrewState& rival = s.crews[size_t(b.rival)];
        if (!b.won) {
            // The staked car (the garage's last since the save) is gone.
            if (!s.garage.empty()) s.garage.pop_back();
            rival.pinkSlips = 0;
            career_.pinkSlipLost = true;
        } else if (int(s.garage.size()) < kGarageSize) {
            // A copy of the rival leader's car joins the garage.
            for (const Meeting::GridEntry& g : meeting_.grid()) {
                if (g.crew != b.rival || g.member != 0) continue;
                // (in its crew's look, which it keeps)
                CarRecord car = career_.crewCarDressed(g.crew, g.car);
                car.damage.fill(0);
                s.garage.push_back(car);
                unlockFitted(s.player, car, career_.data());
                ++rival.pinkSlips;
                break;
            }
        }
        career_.garageChanged();
    }
    b.clear();
}

} // namespace game::career

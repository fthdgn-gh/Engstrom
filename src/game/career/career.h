#pragma once

// A career's rules on its state (docs/formats/career.md): a new career, the
// clock and what each day brings, the events (keeping the list full, the
// calendar's own, making one, the entry check), the dealer, crew mates
// joining, the career's end. Racing an event and its results come later.
//
// Every draw comes from one core::CrtRandom, the game's rand(), in the
// order the document lists them.

#include "core/crt_random.h"
#include "game/career/career_added_cars.h"
#include "game/career/career_advice.h"
#include "game/career/career_cars.h"
#include "game/career/career_data.h"
#include "game/career/career_state.h"

#include <memory>
#include <string>
#include <vector>

namespace game::career {

// A car a crew can bring: the player's garage for crew 0, the rival car
// pool for the others.
struct CrewCar {
    int car = 0;  // car table index
    int carClass = 7;
    int prototypeParts = 0;
    float bhp = 0;
    int value = 0;  // carValue
};

// What the career tells the phone (docs/formats/career.md: the dealer's new
// cars, a crew mate's offer). Not saved; the phone shows them.
struct CareerMessage {
    enum class Kind { DealerStock, JoinOffer, HostChallenge };
    Kind kind = Kind::DealerStock;
    int line = 0;  // game text line (the dealer's)
    int mate = 0;  // JoinOffer: which mate; HostChallenge: which crew
};

// What the career has to tell after an event (docs/formats/career.md,
// "After the race"): the awards (prototype part won, mods unlocked, a crew
// mate's skills) and the respect notes (a category's change, a right
// granted or revoked). Not saved.
struct Award {
    enum class Kind { PrototypePart, Unlocked, CrewChallenge, SkillUp, SkillDown };
    Kind kind = Kind::Unlocked;
    int value = 0;   // the part, the car, the mate
    int detail = 0;  // the part's category, the car
    int car = 0;     // a prototype part: the car (its car table index) it went on
};
struct RespectNote {
    enum class Kind { Up, Down, Granted, Revoked };
    Kind kind = Kind::Up;
    int category = 0;  // Up/Down: the category; Granted/Revoked: the right
    int crew = 0;
    float change = 0;
    int respectBefore = 0;
};

// The meeting's money and race counters (cleared as each meeting opens;
// not in the save).
struct SessionStats {
    int spent = 0, earned = 0;
    int staked = 0, betPayouts = 0;
    int racesEntered = 0, wins = 0;
    std::array<std::array<float, 6>, kMates> skillChanges{};  // per mate: skill, -, aggression, -, -, -
};

// The entry check's answer ("Entering").
struct Entry {
    bool allowed = false;  // can go (race or only watch)
    int reason = 6;        // 6 race; 0, 1, 4, 7 watch; 2, 3, 5 no
    bool canRace() const { return allowed && reason == 6; }
};

// The player's crew from the profile: its name (empty: the game text's) and
// its logo, the CREATE NEW DRIVER choice (0..18; -1 none).
struct PlayerCrew {
    std::string name;
    int logo = -1;
};

class Career {
public:
    Career(std::shared_ptr<const CareerData> data, core::CrtRandom& random);

    // "A new career", with the player's name in their crew.
    void startNew(const std::string& playerName);
    // A saved career: the rival car pool is drawn again. `added`: the
    // profile's data for the cars after the game's (career_added_cars.h).
    void load(CareerState state, const AddedCarsSave& added = {});

    CareerState& state() { return state_; }
    const CareerState& state() const { return state_; }
    const CareerData& data() const { return *data_; }
    // The player's crew as the profile has it (its name and logo; not in
    // the career's save), and what the screens show for a crew: the
    // player's for crew 0, else the crew's own.
    void setPlayerCrew(PlayerCrew crew) { playerCrew_ = std::move(crew); }
    const PlayerCrew& playerCrew() const { return playerCrew_; }
    std::string crewLogo(int crew) const;

    // --- Time ("Time")
    // One day passes.
    void advanceDay();
    // Going to event `slot`: the days pass up to its date.
    void travelTo(int slot);
    // When the calendar opens: its own events ("The calendar's own events"),
    // then the end-of-career check. True when the career was just completed.
    bool openCalendar();

    // --- Events
    Entry entry(const Event& event) const;
    int openEventCount() const;
    const Event* eventOn(Date date) const;  // a used event dated `date`

    // --- The hub ("The hub")
    // As it opens: the bail-out (no cars and too little money) and the free
    // repair (no car fit to race and none affordable to repair). The line of
    // the notice to show, 0 for none.
    int hubOpened();

    // --- The dealer and the workshop ("The car dealer")
    // The dealership or the workshop opened: the first time ends the intro
    // (the lent cars go back).
    void openGarage();
    // The intro's repair bill for the lent car has been charged (the
    // session's: the game keeps it outside the career's save).
    bool introBillCharged = false;
    // A pink slip lost since the calendar last opened: the next race's end
    // goes to the hub, not the garage (the session's, as the game's).
    bool pinkSlipLost = false;
    // The garage cars that could enter the last event travelled to, most
    // powerful first: the test drive's cut scene shows them (the session's,
    // as the game's; docs/formats/career.md, "Test drive").
    std::vector<int> lastEligible;
    // The advice offered and where following it leads (the session's, as the
    // game's; docs/formats/career.md, "Advice").
    AdviceSession advice;
    enum class Deal { Done, NoMoney, GarageFull };
    // The purchase screen opened on stock car `stock`: a Poor car's damage
    // is drawn now (again at every opening), before it is bought.
    void viewStock(int stock);
    // The damage drawn by the last viewStock() (none for a car not Poor).
    const RaceDamage& viewedDamage() const { return viewedDamage_; }
    // Stock car `stock` bought: into the garage (a Poor car with the damage
    // drawn as it was viewed), the stock one fewer.
    Deal buyCar(int stock);
    // Garage car `index` sold for its sell value.
    void sellCar(int index);
    // Garage car `index` repaired for its repair cost.
    Deal repairCar(int index);
    // The hub's DEALERSHIP or WORKSHOP chosen: the money is marked.
    void markMoney() { moneyMark_ = state_.player.money; }
    // Unmarked (after a test drive): the next leave saves.
    void unmarkMoney() { moneyMark_ = -1; }
    // Leaving the dealership, the workshop or a car's menu: true when the
    // money has changed since the mark (the game then autosaves), and the
    // money is marked again. The mark is the session's (not saved); unset
    // (the intro's dealership) it always differs.
    bool moneyChangedSinceMark() {
        const bool changed = state_.player.money != moneyMark_;
        moneyMark_ = state_.player.money;
        return changed;
    }

    // --- Crew mates
    // Mate `mate` joins the player's crew (false when it is full).
    bool addMate(int mate, const std::string& playerName = {});

    // Career progress 0..1 ("The end of the career").
    float progress() const;

    // What the phone is to show, oldest first; taken by the phone.
    std::vector<CareerMessage>& messages() { return messages_; }
    // Seconds until the phone's first message (drawn by a new career).
    float firstMessageWait() const { return firstMessageWait_; }

    // The cars a crew can bring (crew 0 the garage).
    const std::vector<CrewCar>& crewCars(int crew) const { return crew == 0 ? garageCars_ : pool_; }
    // A crew's car as a whole record (its parts and dress): the garage's for
    // crew 0, else the rival pool's.
    const CarRecord& crewCarRecord(int crew, int index) const {
        return crew == 0 ? state_.garage[size_t(index)] : poolRecords_[size_t(index)];
    }
    // A crew's car as it is shown and raced: crews 1..8 in their crew's look
    // (applyCrewLook) on a copy.
    CarRecord crewCarDressed(int crew, int index) const {
        CarRecord car = crewCarRecord(crew, index);
        applyCrewLook(car, crew, *data_);
        return car;
    }
    // The garage's list again after it changed.
    void garageChanged();
    // The dealer's stock drawn again now (as at a new month).
    void restockNow() { restock(); }

    // Tries to make an event on `date` ("Making an event"); true when added.
    bool tryAddEvent(Date date, bool fromCalendar);

    // --- Respect ("Respect")
    // A crew's pending changes applied (with its minimum and its rights);
    // the result is held until the respect screen commits it (commitRespect).
    void applyRespect(int crew);
    void commitRespect();
    // Respect changed at once (leaving an event, a bet, a challenge won):
    // `amount`, never below 0.
    void changeRespect(int crew, int amount);
    // The respect a crew is to have once the notes are shown.
    int respectAfter(int crew) const { return respectAfter_[size_t(crew)]; }
    std::vector<Award>& awards() { return awards_; }
    std::vector<RespectNote>& respectNotes() { return notes_; }
    SessionStats& stats() { return stats_; }
    // Money in or out (never below 0), counted in the session's totals.
    void addMoney(int amount);
    // What the game's price comes to in this career (CareerOptions).
    int price(int amount) const { return data_->options.price(amount); }
    // The entry fee the player pays.
    int feeOf(const Event& e) const { return price(e.fee); }

    // --- Events the phone books ("The phone")
    enum class Special { HostChallenge, PinkSlip, CrewChallenge };
    // The first day after today with no event.
    Date nextFreeDay() const;
    // A host challenge, pink slip or crew challenge (`challenge` 0..2) with
    // crew `host` on `date`; its slot, -1 when the date is taken or the list
    // is full.
    int addSpecialEvent(Special kind, int host, Date date, int challenge = -1);

    // A history sample (the graphs) of the money and the rivals' respect.
    void sampleHistory();
    // The career's rand().
    core::CrtRandom& random() { return random_; }

private:
    int viewedStock_ = -1;     // the stock car the purchase screen shows
    RaceDamage viewedDamage_;  // ... its damage (a Poor car's)
    int moneyMark_ = -1;       // the money at the last leave (moneyChangedSinceMark)
    void resetCrews();
    void resetPlayer();
    void resetMates();
    void buildPool();
    // A loaded save's car numbers this install has no car for (an added
    // car taken out since): the dealer's stock of it dropped, an event's
    // model criterion cleared.
    void dropUnknownCars();
    void fillStartingGarage();
    void restock();
    StockCar makeStockCar(int car);
    void setUpIntro();
    // A new event's parts prize: the garage car it is for, or none.
    const CarRecord* pickPartsPrizeCar();
    void topUp();
    void dailyMateCheck();
    void applyRights(int crew);

    int pickClass(int crew);
    bool comesTo(int crew, const Event& event);
    void fillRace(Event& event);
    void setConditions(Event& event);
    bool addToList(const Event& event);

    // Counting the crew's cars that fit the event at its class.
    int countCars(int crew, const Event& event, int country, int make, int model) const;
    int countProto(int crew, int carClass) const;
    int countOfClass(int crew, int carClass) const;

    std::shared_ptr<const CareerData> data_;
    core::CrtRandom& random_;
    CareerState state_;
    PlayerCrew playerCrew_;
    std::vector<CrewCar> pool_, garageCars_;
    std::vector<CarRecord> poolRecords_;
    std::vector<CareerMessage> messages_;
    float firstMessageWait_ = 0;
    std::array<int, kCrews> respectAfter_{};
    std::vector<Award> awards_;
    std::vector<RespectNote> notes_;
    SessionStats stats_;
};

} // namespace game::career

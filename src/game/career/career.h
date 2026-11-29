#pragma once

// A career's rules on its state (docs/formats/career.md): a new career, the
// clock and what each day brings, the events (keeping the list full, the
// calendar's own, making one, the entry check), the dealer, crew mates
// joining, the career's end. Racing an event and its results come later.
//
// Every draw comes from one core::CrtRandom, the game's rand(), in the
// order the document lists them.

#include "core/crt_random.h"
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
    enum class Kind { DealerStock, JoinOffer };
    Kind kind = Kind::DealerStock;
    int line = 0;  // game text line (the dealer's)
    int mate = 0;  // JoinOffer: which mate
};

// The entry check's answer ("Entering").
struct Entry {
    bool allowed = false;  // can go (race or only watch)
    int reason = 6;        // 6 race; 0, 1, 4, 7 watch; 2, 3, 5 no
    bool canRace() const { return allowed && reason == 6; }
};

class Career {
public:
    Career(std::shared_ptr<const CareerData> data, core::CrtRandom& random);

    // "A new career", with the player's name in their crew.
    void startNew(const std::string& playerName);
    // A saved career: the rival car pool is drawn again.
    void load(CareerState state);

    CareerState& state() { return state_; }
    const CareerState& state() const { return state_; }
    const CareerData& data() const { return *data_; }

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
    // The garage's list again after it changed.
    void garageChanged();

    // Tries to make an event on `date` ("Making an event"); true when added.
    bool tryAddEvent(Date date, bool fromCalendar);

    // A history sample (the graphs) of the money and the rivals' respect.
    void sampleHistory();
    // The career's rand().
    core::CrtRandom& random() { return random_; }

private:
    void resetCrews();
    void resetPlayer();
    void resetMates();
    void buildPool();
    void fillStartingGarage();
    void restock();
    StockCar makeStockCar(int car);
    void setUpIntro();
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
    std::vector<CrewCar> pool_, garageCars_;
    std::vector<CareerMessage> messages_;
    float firstMessageWait_ = 0;
};

} // namespace game::career

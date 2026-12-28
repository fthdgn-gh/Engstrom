#include "career_phone_screens.h"

#include "career_text.h"
#include "core/text.h"
#include "game/hud/race_hud.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace engstrom {

namespace {

using Call = game::career::PhoneCall;

// docs/formats/career.md, "The phone": the phones' pictures (their prices:
// config/career.toml).
const char* const kModels[6] = {"ui_moto", "ui_moto_02", "ui_sharp_01", "ui_sharp_02", "ui_sony_02", "ui_sony"};

constexpr const char* kPanel[] = {"DATA1", "DATA2", "DATA3", "DATA4", "METER1", "METER2", "METER3", "METER4"};

} // namespace

std::string CareerPhoneScreens::line(int n) const {
    return n >= 0 && size_t(n) < strings_.size() ? strings_[size_t(n)] : std::string();
}

void CareerPhoneScreens::use(game::career::Career* career) {
    if (career == career_) return;
    career_ = career;
    phone_ = career ? std::make_unique<game::career::CareerPhone>(*career, strings_) : nullptr;
}

bool CareerPhoneScreens::deliver(float seconds, const std::string& screen) {
    return phone_ && phone_->step(seconds, screen);
}

void CareerPhoneScreens::openByPlayer() {
    if (phone_) phone_->open();
}

void CareerPhoneScreens::showModel(play::FrontEndWindow& phone) const {
    const int m = career_ ? career_->state().phone.model : 0;
    phone.screen().setTexture("MOBILE", kModels[m >= 1 && m <= 5 ? m : 0]);
}

void CareerPhoneScreens::showPicture(play::FrontEndWindow& phone, int type, int value) const {
    // A crew leader's portrait, a crew mate's, the dealer's; nothing else
    // changes it.
    scene::UiScreen& s = phone.screen();
    if (type == 0 && value >= 0 && value < game::career::kCrews)
        s.setTexture("PIC_PICTURE", careerLeaderTexture(value));
    if (type == 1) {
        char name[32];
        std::snprintf(name, sizeof name, "ui_crewmember_%02d", value);
        s.setTexture("PIC_PICTURE", name);
    }
    if (type == 2) s.setTexture("PIC_PICTURE", "ui_MrJeff");
}

// --- The phone ---------------------------------------------------------------------------

bool CareerPhoneScreens::openPhone(play::FrontEndWindow& w) {
    if (!phone_) return false;
    spoken_.clear();
    scene::UiScreen& s = w.screen();
    const Call& call = phone_->call();
    showPicture(w, call.type, call.value);
    showModel(w);
    s.setText("MESSAGE", "");
    s.setMultiline("MESSAGE", true);
    s.setText("CALLER", "");
    for (const char* id : {"PIC_PICTURE", "PIC_BORDER"}) s.setVisible(id, true);
    picHidden_ = false;
    const bool contacts = phone_->state() == 1;
    if (contacts) s.setText("CALLER", line(314));  // "CONTACTS"
    for (const char* id : {"SEL2_TEXT", "SEL2_BUT"}) s.setVisible(id, contacts);
    s.setVisible("ANSWER", phone_->state() == 3);
    s.setHighlighted("ANSWER", true);
    ringT_ = 10.0f;
    return contacts;
}

CareerPhoneScreens::Choice CareerPhoneScreens::stepPhone(play::FrontEndWindow& w, frontend::UiCode code,
                                                         frontend::UiSounds& sounds, float seconds) {
    using C = frontend::UiCode;
    if (!phone_) return Choice::Close;
    scene::UiScreen& s = w.screen();
    for (const char* id : {"BACK_BUT", "BACK_TEXT"}) s.setVisible(id, false);
    const Call& call = phone_->call();
    switch (phone_->state()) {
        case 0:
            return Choice::Close;
        case 1:
            s.setVisible("ANSWER", false);
            for (const char* id : {"BACK_BUT", "BACK_TEXT"}) s.setVisible(id, true);
            if (code == C::Back) {
                phone_->hangUp();
                return Choice::Close;
            }
            return Choice::None;
        case 2: {
            for (const char* id : {"SEL2_TEXT", "SEL2_BUT"}) s.setVisible(id, false);
            for (const char* id : {"BACK_BUT", "BACK_TEXT"}) s.setVisible(id, true);
            if (code == C::Back) {
                phone_->hangUp();
                return Choice::Close;
            }
            // "RINGING", 0.8 s of each second; the ring every 2 s.
            blinkT_ += seconds;
            if (blinkT_ > 1.0f) blinkT_ -= 1.0f;
            s.setText("CALLER", blinkT_ > 0.2f ? line(1638) : std::string());
            ringT_ += seconds;
            if (ringT_ > 2.0f) {
                ringT_ = 0;
                sounds.play("RingOut");
            }
            if (!phone_->stepRingOut(seconds, code == C::Select)) return Choice::None;
            s.setText("CALLER", "");
            s.setText("MESSAGE", call.text);
            sayLine();
            for (const char* id : {"BACK_BUT", "BACK_TEXT"}) s.setVisible(id, false);
            return Choice::Answers;
        }
        case 3:
            for (const char* id : {"SEL2_TEXT", "SEL2_BUT"}) s.setVisible(id, false);
            ringT_ += seconds;
            if (ringT_ > 2.0f) {
                ringT_ = 0;
                sounds.play("RingIn");
            }
            // The dealer's news rings as "NEW MESSAGE".
            s.setText("CALLER", call.kind == Call::Dealer ? line(336) : call.caller);
            if (code != C::Select) return Choice::None;
            phone_->answer();
            s.setVisible("ANSWER", false);
            s.setText("MESSAGE", call.text);
            sayLine();
            if (call.kind == Call::Dealer) s.setText("CALLER", call.caller);
            return Choice::Answers;
        case 4:
            for (const char* id : {"SEL2_TEXT", "SEL2_BUT"}) s.setVisible(id, false);
            s.setText("MESSAGE", call.text);
            sayLine();
            return Choice::Answers;
        default:
            return Choice::None;
    }
}

void CareerPhoneScreens::sayLine() {
    // Each call and each reply speaks once, as its text first shows: a crew
    // leader's line (speaker = the crew, ids 0..32); crew mates and the
    // dealer are silent.
    const Call& call = phone_->call();
    const std::string key = call.caller + "|" + std::to_string(call.kind) + "|" + std::to_string(call.speech) + "|" +
                            call.text + "|" + std::to_string(call.answers.size());
    if (key == spoken_) return;
    spoken_ = key;
    if (speak_ && call.speech >= 0 && call.speech < 33 && call.speaker >= 1)
        speak_((call.speaker - 1) * 33 + call.speech);
}

int CareerPhoneScreens::takeBooked() {
    return phone_ ? phone_->takeBooked() : -1;
}

bool CareerPhoneScreens::takeRespectChange(game::career::CareerPhone::RespectChange& out) {
    return phone_ && phone_->takeRespectChange(out);
}

// --- The contacts ------------------------------------------------------------------------

void CareerPhoneScreens::openContacts(play::FrontEndWindow& w) {
    // The names as stored; the cursor on the first.
    std::vector<std::string> captions;
    std::vector<frontend::MenuItem> items;
    if (phone_) {
        const auto contacts = phone_->contacts();
        for (size_t n = 0; n < contacts.size(); ++n) {
            frontend::MenuItem item;
            item.caption = contacts[n].name;
            item.value = float(n);
            captions.push_back(item.caption);
            items.push_back(item);
        }
    }
    w.screen().setMenuItems("MENU", captions);
    if (frontend::Menu* menu = w.menus().find("MENU")) {
        menu->setItems(items);
        menu->select(0);
    }
}

CareerPhoneScreens::ContactChoice CareerPhoneScreens::stepContacts(play::FrontEndWindow& w, play::FrontEndWindow& phone,
                                                                   frontend::UiCode code, frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    if (!phone_) return ContactChoice::Back;
    showModel(phone);
    const frontend::Menu* menu = w.menus().find("MENU");
    const frontend::MenuItem* item = menu ? menu->selectedItem() : nullptr;
    const auto contacts = phone_->contacts();
    // Following a challenge or pink slip advice: the advised crew is called
    // at once.
    const int advised = phone_->state() == 1 ? phone_->advisedContact() : -1;
    if (advised >= 0) code = C::Select;
    const int n = advised >= 0 ? advised : item ? int(item->value) : -1;
    // The portrait follows the cursor: the leader of crew `value` (as the
    // game codes it, for a crew mate's contact too).
    if (n >= 0 && n < int(contacts.size()) && contacts[size_t(n)].value >= 0 &&
        contacts[size_t(n)].value < game::career::kCrews)
        phone.screen().setTexture("PIC_PICTURE", careerLeaderTexture(contacts[size_t(n)].value));
    if (code == C::Select && n >= 0) {
        phone_->dial(n);
        sounds.play("CLICK");
        sounds.play("Dial");
        ringT_ = -1.0f;
        return ContactChoice::Dialled;
    }
    if (code == C::Select2 && phone_->state() == 1) {
        sounds.play("CLICK");
        return ContactChoice::ChangePhone;
    }
    if (code == C::Back) {
        phone_->hangUp();
        if (speak_) speak_(-1);
        sounds.play("CLICK");
        return ContactChoice::Back;
    }
    return ContactChoice::None;
}

// --- The answers -------------------------------------------------------------------------

void CareerPhoneScreens::hidePanel(play::FrontEndWindow& w) const {
    for (const char* id : kPanel) w.screen().setVisible(id, false);
}

bool CareerPhoneScreens::openAnswers(play::FrontEndWindow& w) {
    if (!phone_) return false;
    const Call& call = phone_->call();
    std::vector<std::string> captions;
    std::vector<frontend::MenuItem> items;
    for (size_t k = 0; k < call.answers.size(); ++k) {
        frontend::MenuItem item;
        item.caption = call.answers[k];
        item.value = float(k);
        captions.push_back(item.caption);
        items.push_back(item);
    }
    w.screen().setMenuItems("MENU", captions);
    if (frontend::Menu* menu = w.menus().find("MENU")) {
        menu->setItems(items);
        menu->select(0);
    }
    for (const char* id : {"DATA1", "DATA2", "DATA3", "DATA4"}) w.screen().setMultiline(id, true);
    hidePanel(w);
    // A crew mate's call shows the mate's meters.
    if (call.kind == Call::MateOffer || call.kind == Call::MateCall) mate_ = call.value;
    // The host rights note, the first host challenge of a career.
    game::career::Phone& p = career_->state().phone;
    if (call.kind == Call::HostChallenge && !p.hostRightsExplained) {
        p.hostRightsExplained = 1;
        return true;
    }
    return false;
}

bool CareerPhoneScreens::stepAnswers(play::FrontEndWindow& w, play::FrontEndWindow& phone, frontend::UiCode code,
                                     frontend::UiSounds& sounds) {
    if (!phone_) return true;
    scene::UiScreen& s = w.screen();
    const Call call = phone_->call();
    const frontend::Menu* menu = w.menus().find("MENU");
    const frontend::MenuItem* item = menu ? menu->selectedItem() : nullptr;
    if (code == frontend::UiCode::Select && item) {
        const int answer = int(item->value);
        // A mate's meters stay on the reply to "Join my crew?".
        if (!(call.kind == Call::MateCall && answer == 0)) mate_ = -1;
        phone_->choose(answer);
        sounds.play("CLICK");
        return true;
    }
    const int n = item ? int(item->value) : 0;
    const auto hidePictures = [&] {
        for (const char* id : {"PIC_PICTURE", "PIC_BORDER"}) phone.screen().setVisible(id, false);
        picHidden_ = true;
    };
    if (call.kind == Call::ChallengeList && n < 3 && call.value > 0 && call.value < game::career::kCrews) {
        // The challenge under the cursor: its kind (and "Completed"), its
        // car, its target.
        const auto& ch = career_->data().crews[size_t(call.value)].challenges[size_t(n)];
        const bool won = career_->state().crews[size_t(call.value)].challengeWon[size_t(n)] != 0;
        hidePictures();
        hidePanel(w);
        const int type = int(ch.type);
        s.setText("DATA1", line(372 + type) + (won ? " (" + line(338) + ")" : std::string()));
        const int car = career_->data().carIndex(ch.car);
        const auto& info = career_->data().cars[size_t(car)];
        s.setText("DATA2", info.def ? info.def->displayName : info.id);
        std::string target;
        if (type == 3) {
            target = line(176) + " " + core::withThousands(ch.target);
        } else if (type == 2) {
            target = miles_ ? core::withThousands(ch.target) + " " + line(1494)
                            : core::withThousands(int(float(ch.target) * 1.6093f)) + " " + line(1495);
        } else {
            target = line(177) + " " + game::formatRaceTime(float(ch.target));
        }
        s.setText("DATA3", target);
        for (const char* id : {"DATA1", "DATA2", "DATA3"}) s.setVisible(id, true);
    } else if (mate_ >= 0 && mate_ < game::career::kMates) {
        // The mate's Skill and Composure.
        const auto& m = career_->state().mates[size_t(mate_)];
        hidePictures();
        hidePanel(w);
        s.setText("DATA1", line(1767));
        s.setText("DATA3", line(1769));
        s.setValue("METER1", m.ability * 0.01f);
        s.setValue("METER3", m.recover * 0.01f);
        for (const char* id : {"DATA1", "METER1", "DATA3", "METER3"}) s.setVisible(id, true);
    } else {
        hidePanel(w);
    }
    return false;
}

// --- Another phone -----------------------------------------------------------------------

CareerPhoneScreens::ChooseChoice CareerPhoneScreens::stepChoose(play::FrontEndWindow& w, frontend::UiCode code,
                                                                frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    if (!career_) return ChooseChoice::Close;
    const frontend::Menu* names = w.menus().find("MOBILENAMES");
    const frontend::MenuItem* item = names ? names->selectedItem() : nullptr;
    choosing_ = item ? std::clamp(int(item->value), 0, 5) : 0;
    if (code == C::Back) {
        sounds.play("CLICK");
        return ChooseChoice::Close;
    }
    if (code != C::Select) return ChooseChoice::None;
    sounds.play("CLICK");
    if (choosing_ == career_->state().phone.model) return ChooseChoice::Close;
    return career_->state().player.money >= priceOf(choosing_) ? ChooseChoice::AskBuy : ChooseChoice::NoCash;
}

int CareerPhoneScreens::priceOf(int model) const {
    const auto& prices = career_->data().phonePrices;
    return model >= 0 && model < int(prices.size()) ? career_->price(prices[size_t(model)]) : 0;
}

std::string CareerPhoneScreens::price() const {
    return careerMoney(priceOf(choosing_));
}

void CareerPhoneScreens::buy() {
    if (!career_) return;
    career_->addMoney(-priceOf(choosing_));
    career_->state().phone.model = choosing_;
}

} // namespace engstrom

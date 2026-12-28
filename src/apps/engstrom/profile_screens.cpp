#include "profile_screens.h"

#include "core/game_files.h"
#include "core/log.h"
#include "core/text.h"
#include "game/hud/accessibility.h"

#include <cctype>
#include <cstdint>

namespace engstrom {

namespace {

// english.txt lines the screens show.
constexpr size_t kDriverTitle = 472;  // NEW DRIVER NAME
constexpr size_t kCrewTitle = 473;    // NEW CREW NAME
constexpr size_t kDriverText = 167;   // Player
constexpr size_t kCrewText = 169;     // MyCrew
constexpr size_t kMostLetters = 15;
constexpr size_t kLeastLetters = 1;

// The logos the code offers: the window's 20 but _19 (its 19th).
constexpr size_t kWindowLogos = 20;
constexpr size_t kLeftOutLogo = 18;

std::vector<std::string> words(const std::vector<uint8_t>& data) {
    // One word a line (CR or LF), lower case.
    std::vector<std::string> out;
    std::string word;
    for (const uint8_t b : data) {
        if (b == '\r' || b == '\n') {
            word = core::trim(word);
            if (!word.empty()) out.push_back(core::toLower(word));
            word.clear();
        } else {
            word += char(b);
        }
    }
    word = core::trim(word);
    if (!word.empty()) out.push_back(core::toLower(word));
    return out;
}

// A letter in upper or lower case.
// The symbols page: what each letter key types (the online keyboards).
char symbolOf(char letter) {
    static const std::string kLetters = "QWERTYUIOPASDFGHJKLZXCVBNM";
    static const std::string kSymbols = "\"#$%&'()*+/:;<=>?[]^_`{|}~";
    const size_t at = kLetters.find(char(std::toupper(static_cast<unsigned char>(letter))));
    return at == std::string::npos ? letter : kSymbols[at];
}

char caseOf(char c, bool upper) {
    const auto u = static_cast<unsigned char>(c);
    return char(upper ? std::toupper(u) : std::tolower(u));
}

} // namespace

ProfileScreens::ProfileScreens(const std::vector<std::string>& strings, std::string gameDir)
    : strings_(strings), gameDir_(std::move(gameDir)) {}

std::string ProfileScreens::line(size_t n) const {
    return n < strings_.size() ? strings_[n] : std::string();
}

void ProfileScreens::start() {
    name_.clear();
    crew_.clear();
    logo_ = phone_ = 0;
    ask(Entry::Driver);
}

void ProfileScreens::ask(Entry entry, bool keepName) {
    entry_ = entry;
    if (entry == Entry::Driver) {
        text_ = keepName && !name_.empty() ? name_ : line(kDriverText);
    } else {
        text_ = line(kCrewText);
    }
    defaultShown_ = true;
    caps_ = shiftPending_ = false;  // the keys open in lower case
}

void ProfileScreens::askText(TextEntry entry) {
    entry_ = Entry::Text;
    textEntry_ = std::move(entry);
    // The old value is the starting text: the first key replaces it.
    text_ = textEntry_.text;
    defaultShown_ = !text_.empty();
    caps_ = shiftPending_ = symbolsShown_ = false;
}

// --- The keyboard ------------------------------------------------------------------

void ProfileScreens::openKeyboard(play::FrontEndWindow& w) {
    focus_ = std::make_unique<frontend::ButtonFocus>(w.screen().window());
    // (BLANK1..5 are keys too, drawn, typing nothing.) SYMBOLS is the online
    // windows' only: its prompt hidden here, as the game does.
    const bool symbols = entry_ == Entry::Text && textEntry_.symbols;
    w.screen().setVisible("SELECTC", symbols);
    w.screen().setVisible("SYMBOLS_TEXT", symbols);
    // The small text is for longer entries than these (over 26 letters).
    w.screen().setVisible("STRING_SMALL", false);
    show(w);
}

void ProfileScreens::show(play::FrontEndWindow& w) const {
    if (entry_ == Entry::Text) {
        // Longer than 26: the small text (textElement).
        const bool small = textElement() == "STRING_SMALL";
        w.screen().setText("INSTRUCTION", textEntry_.title);
        w.screen().setVisible("STRING", !small);
        w.screen().setVisible("STRING_SMALL", small);
        w.screen().setText(small ? "STRING_SMALL" : "STRING",
                           textEntry_.masked ? std::string(text_.size(), '*') : text_);
    } else {
        w.screen().setText("INSTRUCTION", line(entry_ == Entry::Driver ? kDriverTitle : kCrewTitle));
        w.screen().setText("STRING", text_);
    }
    if (!focus_) return;
    // As the game colours them (docs/formats/front-end.md, "The name
    // keyboard"): every key's letter blue, the focused one's yellow and its
    // box grey; a key this name may not hold, and DONE while the name is
    // empty, dark red. The letter keys show the case they type.
    static constexpr float kBlue[4] = {0.0f, 180.0f / 255.0f, 1.0f, 1.0f};
    static constexpr float kYellow[4] = {236.0f / 255.0f, 236.0f / 255.0f, 1.0f / 255.0f, 1.0f};
    static constexpr float kRed[4] = {128.0f / 255.0f, 0.0f, 0.0f, 200.0f / 255.0f};
    static constexpr float kBox[4] = {0.0f, 0.0f, 0.0f, 175.0f / 255.0f};
    static constexpr float kFocusedBox[4] = {64.0f / 255.0f, 64.0f / 255.0f, 64.0f / 255.0f, 175.0f / 255.0f};
    const auto bad = game::accessibility().colour(game::Signal::Bad, kRed);
    const bool upper = upperShown();
    for (const std::string& id : focus_->buttons()) {
        const std::string key = core::toUpper(id);
        bool refused = false;
        if (key.size() == 2 && key[0] == 'B') {
            char c = key[1];
            if (std::isalpha(static_cast<unsigned char>(c))) {
                c = symbolsShown_ ? symbolOf(c) : caseOf(c, upper);
                w.screen().setText(id, std::string(1, c));
            }
            refused = !allowed(c);
        } else if (key == "SPACE") {
            refused = !allowed(' ');
        } else if (key == "DONE") {
            refused = text_.size() < kLeastLetters;
        }
        const bool focused = focus_->focused(id);
        w.screen().setTextColour(id, refused ? bad.data() : kBlue);
        w.screen().setHighTextColour(id, refused ? bad.data() : kYellow);
        w.screen().setColour(id, focused ? kFocusedBox : kBox);
        w.screen().setHighlighted(id, focused);
    }
}

bool ProfileScreens::allowed(char c) const {
    if (entry_ == Entry::Text) return textEntry_.allowed ? textEntry_.allowed(c, text_.empty() || defaultShown_) : true;
    // The driver: letters and digits; the crew: a space too.
    const unsigned char u = static_cast<unsigned char>(c);
    return std::isalnum(u) || (c == ' ' && entry_ == Entry::Crew);
}

void ProfileScreens::add(char c, frontend::UiSounds& sounds) {
    if (!allowed(c)) {
        sounds.play("NO");
        return;
    }
    if (defaultShown_) {
        text_.clear();
        defaultShown_ = false;
    }
    if (text_.size() >= (entry_ == Entry::Text ? textEntry_.most : kMostLetters)) return;
    text_ += c;
    sounds.play("CLICK");
}

void ProfileScreens::erase() {
    if (!text_.empty()) text_.pop_back();
}

void ProfileScreens::type(play::FrontEndWindow& w, char c, frontend::UiSounds& sounds) {
    // A PC letter comes in the case the keys show: CAPS against SHIFT (the
    // on-screen one pending, or the PC's held, which made `c` upper case).
    if (std::isalpha(static_cast<unsigned char>(c))) {
        c = caseOf(c, caps_ != (shiftPending_ || std::isupper(static_cast<unsigned char>(c))));
    }
    shiftPending_ = false;  // any key, typed or refused
    if (c == '\b') {
        // The keyboard's backspace wipes the text it opened with.
        if (defaultShown_) {
            text_.clear();
            defaultShown_ = false;
        } else {
            erase();
        }
        sounds.play("CLICK");
    } else {
        add(c, sounds);
    }
    show(w);
}

void ProfileScreens::setShiftHeld(play::FrontEndWindow& w, bool held, frontend::UiSounds& sounds) {
    if (held == shiftHeld_) return;
    if (held) {
        shiftPending_ = false;  // pressing Shift cancels the on-screen SHIFT
        sounds.play("CLICK");
    }
    shiftHeld_ = held;
    show(w);
}

ProfileScreens::Choice ProfileScreens::stepKeyboard(play::FrontEndWindow& w, frontend::UiCode code,
                                                    frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    if (!focus_) return Choice::None;
    if (code == C::Back) return Choice::Back;
    if (code == C::Select3 && entry_ == Entry::Text && textEntry_.symbols) {
        // SYMBOLS: the letter keys' symbols page, and back.
        symbolsShown_ = !symbolsShown_;
        sounds.play("CLICK");
        show(w);
        return Choice::None;
    }
    if (code == C::Select2) {
        // CAPS: a lock (leaving the symbols page); with a SHIFT pending it
        // only cancels the SHIFT.
        symbolsShown_ = false;
        if (shiftPending_) {
            shiftPending_ = false;
        } else {
            caps_ = !caps_;
        }
        sounds.play("CLICK");
        show(w);
        return Choice::None;
    }
    if (code == C::Up || code == C::Down || code == C::Left || code == C::Right) {
        if (focus_->step(code)) sounds.play("SELECT");
        show(w);
        return Choice::None;
    }
    if (code != C::Select) return Choice::None;
    const std::string id = core::toUpper(focus_->focused());
    // Every key press ends a pending SHIFT; a letter is typed with it first.
    const bool upper = upperShown();
    const bool wasShift = shiftPending_;
    shiftPending_ = false;
    if (id == "DONE") {
        if (text_.size() < kLeastLetters) {
            sounds.play("NO");
            return Choice::None;
        }
        sounds.play("CLICK");
        // The bad words: the names', and the online nickname's.
        if ((entry_ != Entry::Text || textEntry_.checkWords) && badName(text_)) return Choice::Illegal;
        if (entry_ != Entry::Text) (entry_ == Entry::Driver ? name_ : crew_) = text_;
        return Choice::Done;
    }
    if (id == "BACKSPACE") {
        // The on-screen key takes one letter, the opening text's too.
        defaultShown_ = false;
        erase();
        sounds.play("CLICK");
    } else if (id == "SHIFT") {
        shiftPending_ = !wasShift;
        sounds.play("CLICK");
    } else if (id == "SPACE") {
        add(' ', sounds);
    } else if (id.size() == 2 && id[0] == 'B') {
        // A key types its caption, in the case it shows.
        char c = id[1];
        if (std::isalpha(static_cast<unsigned char>(c))) c = symbolsShown_ ? symbolOf(c) : caseOf(c, upper);
        add(c, sounds);
    }
    show(w);
    return Choice::None;
}

bool ProfileScreens::badName(const std::string& text) {
    if (!wordsRead_) {
        wordsRead_ = true;
        core::GameFiles files(gameDir_);
        files.mount("scripts.dat");
        if (auto data = files.read("profanities.txt")) badWords_ = words(*data);
        if (auto data = files.read("nonprofanities.txt")) goodWords_ = words(*data);
        if (badWords_.empty()) core::logWarning("profiles: no profanities.txt; names are not checked");
    }
    std::string plain;
    for (const char c : text) {
        if (std::isalnum(static_cast<unsigned char>(c))) plain += char(std::tolower(static_cast<unsigned char>(c)));
    }
    bool bad = false;
    for (const std::string& w : badWords_) bad = bad || plain.find(w) != std::string::npos;
    if (!bad) return false;
    for (const std::string& w : goodWords_) {
        if (plain.find(w) != std::string::npos) return false;
    }
    return true;
}

// --- The logo and the phone ----------------------------------------------------------

void ProfileScreens::openLogo(play::FrontEndWindow& w) {
    // (Once: the window keeps its rows from one visit to the next.)
    frontend::Menu* menu = w.menus().find("MENU");
    if (!menu) return;
    if (menu->items().size() == kWindowLogos) w.eraseMenuItemAt("MENU", kLeftOutLogo);
    menu->select(logo_ < int(menu->items().size()) ? logo_ : 0);
}

ProfileScreens::Choice ProfileScreens::stepLogo(play::FrontEndWindow& w, frontend::UiCode code) {
    if (code == frontend::UiCode::Back) return Choice::Back;
    if (code != frontend::UiCode::Select) return Choice::None;
    const frontend::Menu* menu = w.menus().find("MENU");
    if (!menu || menu->items().empty()) return Choice::None;
    logo_ = menu->selected();  // the row: 0..18
    return Choice::Done;
}

void ProfileScreens::openPhone(play::FrontEndWindow& w) {
    if (frontend::Menu* names = w.menus().find("MOBILENAMES")) names->select(phone_);
    if (frontend::Menu* pictures = w.menus().find("PHONEMENU")) pictures->select(phone_);
}

ProfileScreens::Choice ProfileScreens::stepPhone(play::FrontEndWindow& w, frontend::UiCode code) {
    frontend::Menu* names = w.menus().find("MOBILENAMES");
    frontend::Menu* pictures = w.menus().find("PHONEMENU");
    // The picture follows the name (Open: how the game keeps them in step).
    if (names && pictures && pictures->selected() != names->selected()) pictures->select(names->selected());
    if (code == frontend::UiCode::Back) return Choice::Back;
    if (code != frontend::UiCode::Select || !names) return Choice::None;
    const frontend::MenuItem* item = names->selectedItem();
    if (!item) return Choice::None;
    phone_ = int(item->value);  // 0..5
    return Choice::Done;
}

} // namespace engstrom

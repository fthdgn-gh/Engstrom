#include "online_screens.h"

#include "assets/frontend/languages.h"
#include "core/log.h"
#include "core/text.h"
#include "net/online/gamespy.h"
#include "net/udp_socket.h"

#include <algorithm>

namespace engstrom {

namespace {

// english.txt lines.
constexpr size_t kOnline = 1493;
constexpr size_t kChooseNick = 683, kEnterNick = 684, kEnterEmail = 685, kChoosePassword = 686, kVerifyPassword = 687,
                 kEnterPassword = 688;
constexpr int kBadNick = 1538, kBadEmail = 1539, kBadPassword = 1540, kPasswordsDiffer = 1541;
constexpr size_t kPublic = 691, kPrivate = 692, kFirstGroup = 716, kAllCars = 723, kFirstMods = 1907, kYes = 105,
                 kAny = 668;
constexpr int kNeedCareer = 660;

constexpr int kAnyValue = 9999;
constexpr int kMostPlayers = 6;
// (Engstrom's) the master's challenge awaited this long before CREATING
// GAME... gives up (the original waits without end).
constexpr float kListingGivesUp = 30.0f;

// What a field may not start with (the original's keyboards).
bool badFirst(const std::string& s) {
    return !s.empty() && std::string("@+:#").find(s[0]) != std::string::npos;
}

bool validEmail(const std::string& e) {
    const size_t at = e.find('@');
    return !e.empty() && at != std::string::npos && at != 0 && e.back() != '@';
}

std::string stars(const std::string& s) {
    return std::string(s.size(), '*');
}

} // namespace

OnlineScreens::OnlineScreens(const std::vector<std::string>& strings, const std::vector<std::string>& jetText,
                             LanScreens& lan)
    : strings_(strings), jetText_(jetText), lan_(lan) {}

OnlineScreens::~OnlineScreens() = default;

std::string OnlineScreens::line(size_t n) const {
    return n < strings_.size() ? strings_[n] : std::string();
}

std::string OnlineScreens::jetLine(size_t n) const {
    return n < jetText_.size() ? jetText_[n] : std::string();
}

void OnlineScreens::signOut() {
    play_.reset();
    lan_.close();
    if (account_) account_->logout();
    account_.reset();
    login_.reset();
    nick_.clear();
}

OnlineScreens::Ask OnlineScreens::update(float seconds) {
    Ask ask;
    if (login_) {
        login_->update(seconds);
        if (login_->result() == net::online::Login::Result::LoggedIn) {
            account_ = login_->takeAccount();
            login_.reset();
            nick_ = edit_.nick;
            core::logInfo("online: logged in as " + nick_);
            ask.closeMessage = true;
            ask.window = "online_main";
        } else if (login_->result() == net::online::Login::Result::Failed) {
            messageLine_ = login_->failedLine();
            login_.reset();
            ask.closeMessage = true;
            ask.message = "online_error";
        }
    }
    if (account_) {
        account_->update(seconds);
        if (account_->state() == net::online::AccountConnection::State::Failed) {
            // The account's connection lost: signed out (the original's
            // error callback logs off too).
            core::logWarning("online: the account's connection was lost");
            signOut();
        }
    }
    if (play_) {
        play_->update(seconds);
        if (creating_) {
            creatingFor_ += seconds;
            if (play_->listed()) {
                creating_ = false;
                ask.closeMessage = true;
                ask.window = "link_lobby";
            } else if (play_->failed() || creatingFor_ > kListingGivesUp) {
                // "Connection to network lost. Please try again."
                creating_ = false;
                play_->stopHosting();
                if (auto* s = lan_.session()) s->leave();
                messageLine_ = -110;
                ask.closeMessage = true;
                ask.message = "online_network_lost";
            }
        }
    }
    return ask;
}

// --- LOGON ---------------------------------------------------------------------------

void OnlineScreens::openLogon(play::FrontEndWindow& w) {
    // The EULA's elements: never shown on PC.
    for (const char* id : {"EULA_OPTIONTEXT", "EULA_VIEWICON", "EULA_WARNING", "EULA_MENU"})
        w.screen().setVisible(id, false);
}

OnlineScreens::Ask OnlineScreens::stepLogon(play::FrontEndWindow& w, frontend::UiCode code,
                                            frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    if (code == C::Back) {
        sounds.play("CLICK");
        return {"back", "", false, "", false};
    }
    if (code != C::Select) return {};
    const frontend::Menu* menu = w.menus().find("MENU");
    const frontend::MenuItem* item = menu ? menu->selectedItem() : nullptr;
    if (!item) return {};
    sounds.play("CLICK");
    if (item->action == "server") {
        editing_ = {Field::Kind::Domain, 0, domain_, 63};
        keyboardReturn_ = "online_logon_gs";
        return {"", "", false, "", true};
    }
    if (domain_.empty()) return {"", "online_no_server", false, "", false};
    if (item->action == "connect") {
        edit_ = store_.load ? store_.load() : assets::OnlineAccount{};
        create_ = false;
        focusAfterKeyboard_.clear();
        return {"connect", "", false, "", false};
    }
    if (item->action == "create") {
        edit_ = {};
        verify_.clear();
        create_ = true;
        focusAfterKeyboard_.clear();
        return {"create", "", false, "", false};
    }
    return {};
}

// --- the account forms ------------------------------------------------------------------

void OnlineScreens::openForm(play::FrontEndWindow& w, bool create) {
    create_ = create;
    focus_ = std::make_unique<frontend::ButtonFocus>(w.screen().window());
    if (!focusAfterKeyboard_.empty()) focus_->focus(focusAfterKeyboard_);
    showForm(w);
}

void OnlineScreens::showForm(play::FrontEndWindow& w) const {
    w.screen().setText("NICK", edit_.nick);
    w.screen().setText("EMAIL", edit_.email);
    w.screen().setText("PASSWORD", stars(edit_.password));
    if (create_) w.screen().setText("VERIFY", stars(verify_));
    if (!focus_) return;
    for (const std::string& id : focus_->buttons()) w.screen().setHighlighted(id, focus_->focused(id));
}

OnlineScreens::Ask OnlineScreens::stepForm(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    if (!focus_ || login_) return {};
    if (code == C::Back) {
        sounds.play("CLICK");
        return {"back", "", false, "", false};
    }
    if (code == C::Up || code == C::Down || code == C::Left || code == C::Right) {
        if (focus_->step(code)) sounds.play("SELECT");
        showForm(w);
        return {};
    }
    if (code != C::Select) return {};
    const std::string id = core::toUpper(focus_->focused());
    sounds.play("CLICK");
    keyboardReturn_ = create_ ? "online_create_gs" : "online_connect_gs";
    const auto ask = [&](Field::Kind kind, size_t title, const std::string& text, size_t most, const char* next) {
        editing_ = {kind, title, text, most};
        focusAfterKeyboard_ = next;
        return Ask{"", "", false, "", true};
    };
    if (id == "NICKTITLE" || id == "B_NICK")
        return ask(Field::Kind::Nick, create_ ? kChooseNick : kEnterNick, edit_.nick, 30,
                   create_ ? "B_EMAIL" : "EMAILTITLE");
    if (id == "EMAILTITLE" || id == "B_EMAIL")
        return ask(Field::Kind::Email, kEnterEmail, edit_.email, 50, create_ ? "B_PASSWORD" : "PASSTITLE");
    if (id == "PASSTITLE" || id == "B_PASSWORD")
        return ask(Field::Kind::Password, create_ ? kChoosePassword : kEnterPassword, edit_.password, 30,
                   create_ ? "B_VERIFY" : "B_SUBMIT");
    if (id == "B_VERIFY") {
        editing_ = {Field::Kind::Password, kVerifyPassword, verify_, 30};
        focusAfterKeyboard_ = "B_SUBMIT";
        return {"", "", false, "", true};
    }
    if (id != "B_SUBMIT") return {};
    // SUBMIT's checks, in the original's order.
    const auto refuse = [&](int l) {
        messageLine_ = l;
        return Ask{"", "online_error", false, "", false};
    };
    if (edit_.nick.empty()) return refuse(kBadNick);
    if (!validEmail(edit_.email)) return refuse(kBadEmail);
    if (edit_.password.empty()) return refuse(kBadPassword);
    if (create_ && edit_.password != verify_) return refuse(kPasswordsDiffer);
    // Replacing the profile's account asks first.
    const assets::OnlineAccount stored = store_.load ? store_.load() : assets::OnlineAccount{};
    if (create_) {
        accountChanged_ = true;
        if (!stored.nick.empty()) return {"", "online_replace_account", false, "", false};
    } else {
        accountChanged_ = stored.nick != edit_.nick || stored.email != edit_.email || stored.password != edit_.password;
        if (accountChanged_) return {"", "online_replace_account", false, "", false};
    }
    return replaceAnswered(true);
}

OnlineScreens::Ask OnlineScreens::replaceAnswered(bool yes) {
    if (!yes) return {};
    if (store_.save) store_.save(edit_);
    startLogin();
    return {"", "online_logging_in", false, "", false};
}

void OnlineScreens::startLogin() {
    if (!network_) network_ = std::make_unique<net::online::SystemNetwork>(everyServerAt_);
    const net::online::Game game;
    login_ = std::make_unique<net::online::Login>(*network_, game, net::online::Servers::forDomain(game, domain_),
                                                  net::online::Credentials{edit_.nick, edit_.email, edit_.password},
                                                  create_, [this] { return uint32_t(random_()); });
}

void OnlineScreens::edited(const std::string& text) {
    switch (editing_.kind) {
        case Field::Kind::Nick:
            edit_.nick = text;
            break;
        case Field::Kind::Email:
            edit_.email = text;
            break;
        case Field::Kind::Password:
            (editing_.title == kVerifyPassword ? verify_ : edit_.password) = text;
            break;
        case Field::Kind::Domain:
            domain_ = core::toLower(text);
            if (saveDomain_) saveDomain_(domain_);
            break;
    }
}

// --- ONLINE and MODE SELECT -----------------------------------------------------------

void OnlineScreens::openMain(play::FrontEndWindow& w) {
    w.screen().setVisible("GAMESPY", false);
    w.screen().setText("ONLINE", line(kOnline) + ": " + nick_.substr(0, 20));
    // The game's network and the matchmaking, kept while ONLINE's windows are
    // up.
    if (!play_ && lan_.startNetwork()) {
        if (!network_) network_ = std::make_unique<net::online::SystemNetwork>(everyServerAt_);
        const net::online::Game game;
        net::online::OnlinePlay::Hooks h;
        h.random = [this] { return uint32_t(random_()); };
        h.localAddressToward = [](uint32_t ip) { return net::localAddressToward(ip); };
        play_ = std::make_unique<net::online::OnlinePlay>(
            *network_, game, net::online::Servers::forDomain(game, domain_), lan_.game()->transport(), std::move(h));
    }
}

OnlineScreens::Ask OnlineScreens::stepMain(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    w.screen().setText("ONLINE", line(kOnline) + ": " + nick_.substr(0, 20));
    if (code == C::Back) {
        // The login stays; the game and the matchmaking go.
        sounds.play("CLICK");
        play_.reset();
        lan_.close();
        return {"back", "", false, "", false};
    }
    if (code != C::Select) return {};
    const frontend::Menu* menu = w.menus().find("MENU");
    const frontend::MenuItem* item = menu ? menu->selectedItem() : nullptr;
    if (!item) return {};
    sounds.play("CLICK");
    if (item->action == "quick" || item->action == "search" || item->action == "create") {
        action_ = item->action == "quick" ? 0 : item->action == "search" ? 1 : 2;
        return {"mode", "", false, "", false};
    }
    if (item->action == "sign_out") return {"", "online_sign_out", false, "", false};
    return {"", "not_yet", false, "", false};
}

OnlineScreens::Ask OnlineScreens::stepMode(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    if (code == C::Back) {
        sounds.play("CLICK");
        return {"back", "", false, "", false};
    }
    if (code != C::Select) return {};
    const frontend::Menu* menu = w.menus().find("MENU");
    const frontend::MenuItem* item = menu ? menu->selectedItem() : nullptr;
    if (!item) return {};
    sounds.play("CLICK");
    if (item->action == "career") {
        (void)kNeedCareer;
        return {"", "not_yet", false, "", false};
    }
    if (action_ == 2) {
        backdropChild_ = "online_arcade_create";
        return {"create", "", false, "", false};
    }
    return {"", "not_yet", false, "", false};  // the search: next
}

// --- the arcade game's CREATE ------------------------------------------------------------

void OnlineScreens::openArcadeCreate(play::FrontEndWindow& w) {
    arcadeFocus_ = std::make_unique<frontend::ButtonFocus>(w.screen().window());
    // The cars of the group: not listed yet.
    w.screen().setVisible("CARMENU", false);
    showArcade(w);
}

void OnlineScreens::showArcade(play::FrontEndWindow& w) const {
    scene::UiScreen& s = w.screen();
    s.setText("ACCESS", line(arcade_.access ? kPrivate : kPublic));
    if (arcade_.group == kAnyValue) {
        s.setText("LEVEL", line(kAny));
    } else {
        s.setText("LEVEL", line(arcade_.group == 7 ? kAllCars : kFirstGroup + size_t(arcade_.group)));
    }
    s.setText("MODS", line(kFirstMods + size_t(std::clamp(arcade_.mods, 0, 2))));
    s.setText("COLLISION", arcade_.collision ? line(kYes) : line(kYes + 1));
    if (!arcadeFocus_) return;
    for (const std::string& id : arcadeFocus_->buttons()) s.setHighlighted(id, arcadeFocus_->focused(id));
    // On SUBMIT the CHANGE arrows go.
    const bool onSubmit = arcadeFocus_->focused("B_SUBMIT");
    for (const char* id : {"ARROW1", "ARROW2", "CHANGE"}) s.setVisible(id, !onSubmit);
}

net::online::HostedGame OnlineScreens::hostedGame() const {
    net::online::HostedGame g;
    g.name = nick_;
    g.isPrivate = arcade_.access != 0;
    const net::lan::LanSession* s = lan_.game() ? &lan_.game()->session() : nullptr;
    g.players = s ? int(s->players().size()) : 1;
    g.openSlots = kMostPlayers - g.players;
    g.playing = false;
    for (int id = 0; id < 12; ++id) {
        net::online::HostedGame::Attribute a;
        a.id = id;
        if (id == 0) {
            a.isText = true;
            a.text = nick_;
        }
        a.number = id == 3 ? arcade_.mods : id == 4 ? arcade_.group : id == 11 ? arcade_.collision : 0;
        g.attributes.push_back(a);
    }
    return g;
}

OnlineScreens::Ask OnlineScreens::stepArcadeCreate(play::FrontEndWindow& w, frontend::UiCode code,
                                                   frontend::UiSounds& sounds, const std::string& profileName) {
    using C = frontend::UiCode;
    if (!arcadeFocus_ || creating_) return {};
    if (code == C::Back) {
        sounds.play("CLICK");
        return {"back", "", false, "", false};
    }
    const std::string id = core::toUpper(arcadeFocus_->focused());
    if (code == C::Up || code == C::Down) {
        if (arcadeFocus_->step(code)) sounds.play("SELECT");
        showArcade(w);
        return {};
    }
    if (code == C::Left || code == C::Right) {
        const int step = code == C::Right ? 1 : -1;
        if (id == "B_ACCESS") arcade_.access = 1 - arcade_.access;
        if (id == "B_COLLISION") arcade_.collision = 1 - arcade_.collision;
        if (id == "B_MODS") arcade_.mods = (arcade_.mods + step + 3) % 3;
        if (id == "B_LEVEL") {
            // 0..7, then any (9999), round.
            const int order[9] = {0, 1, 2, 3, 4, 5, 6, 7, kAnyValue};
            int at = 0;
            while (at < 9 && order[at] != arcade_.group) ++at;
            arcade_.group = order[(at + step + 9) % 9];
        }
        if (id != "B_SUBMIT") sounds.play("SELECT");
        showArcade(w);
        return {};
    }
    if (code != C::Select || id != "B_SUBMIT") return {};
    sounds.play("CLICK");
    if (!play_ || !lan_.game()) {
        messageLine_ = -110;
        return {"", "online_network_lost", false, "", false};
    }
    // The LAN game's session, hosted; the game on the master's list.
    net::lan::LanSession& session = lan_.game()->session();
    if (session.inSession()) session.leave();
    const std::string name = profileName.empty() ? std::string("PLAYER") : profileName;
    session.host(std::u16string(nick_.begin(), nick_.end()), {net::lan::LocalPlayer{name.substr(0, 16), {}}},
                 kMostPlayers);
    play_->host(hostedGame());
    creating_ = true;
    creatingFor_ = 0;
    return {"", "online_creating", false, "", false};
}

} // namespace engstrom

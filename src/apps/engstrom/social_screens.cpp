#include "social_screens.h"

// docs/formats/front-end.md, "Friends and players".

#include <algorithm>

namespace engstrom {

namespace {

// english.txt lines.
constexpr size_t kPlaying = 1968, kOnline = 1493, kOffline = 1967, kNoFriends = 1973, kNoPlayers = 1974, kWins = 564,
                 kRaces = 1612, kAcceptRequest = 707, kDeclineRequest = 708, kAcceptInvite = 710, kDeclineInvite = 711,
                 kRemove = 712, kJoin = 713, kInvite = 715, kSendRequest = 695, kRemoveAsk = 1971, kUnsaved = 520,
                 kLeaveSession = 1537, kEndsSession = 1598;
constexpr float kRefillEvery = 1.0f;

// The icons (docs/formats/front-end.md): first match.
std::string friendIcon(const net::online::Friend* f, bool invites) {
    if (!f) return {};
    if (invites && f->invitePending) return "live_gameinvite_rec";
    if (invites && f->inviteSent) return "live_gameinvite_sent";
    if (f->requestPending) return "live_friendinvite_rec";
    if (f->requestSent) return "live_friendinvite_sent";
    if (f->online) return "live_friendonline";
    return {};
}

} // namespace

std::string SocialScreens::line(size_t n) const {
    return n < strings_.size() ? strings_[n] : std::string();
}

std::string SocialScreens::nameOf(const Context& c, uint32_t profile) const {
    if (c.friends) {
        if (const net::online::Friend* f = c.friends->find(profile); f && !f->nick.empty()) return f->nick;
    }
    for (const Player& p : c.players) {
        if (p.profile == profile) return p.name;
    }
    return {};
}

uint32_t SocialScreens::selectedRow(play::FrontEndWindow& w, const char* nameMenu) const {
    const frontend::Menu* m = w.menus().find(nameMenu);
    const frontend::MenuItem* item = m ? m->selectedItem() : nullptr;
    if (!item || item->value < 0 || size_t(item->value) >= rows_.size()) return 0;
    return rows_[size_t(item->value)];
}

void SocialScreens::fillRows(play::FrontEndWindow& w, const char* nameMenu, const std::vector<const char*>& menus,
                             const std::vector<std::vector<std::string>>& columns,
                             const std::vector<std::string>& icons, const std::vector<uint32_t>& profiles) {
    rows_ = profiles;
    std::vector<frontend::MenuItem> items(profiles.size());
    int select = 0;
    for (size_t i = 0; i < items.size(); ++i) {
        items[i].action = "row";
        items[i].value = float(i);
        if (profiles[i] == selected_) select = int(i);
    }
    for (size_t k = 0; k < menus.size(); ++k) {
        w.screen().setMenuItems(menus[k], k < columns.size() ? columns[k] : std::vector<std::string>(items.size()));
        if (frontend::Menu* m = w.menus().find(menus[k])) {
            m->setItems(items);
            if (!items.empty()) m->select(select);
        }
    }
    // The friend icon column (the last), textured.
    w.screen().setMenuItemTextures(menus.back(), icons);
    if (!profiles.empty()) {
        selected_ = profiles[size_t(select)];
    } else {
        selected_ = 0;
    }
    (void)nameMenu;
}

void SocialScreens::showStats(play::FrontEndWindow& w, const Context& c) const {
    // RATING, RANK ("-" for 0), WINS, RACES (wins + losses) and the
    // disconnects as a share of the races; "-" until the stats came.
    scene::UiScreen& s = w.screen();
    const net::online::PlayerStats* st = c.stats && selected_ ? c.stats->find(selected_) : nullptr;
    if (!st || !st->known) {
        for (const char* id : {"RATING", "RANK", "WON", "LOST", "DISCONNECTS"}) s.setText(id, "-");
        return;
    }
    const int races = st->wins + st->losses;
    s.setText("RATING", std::to_string(st->rating));
    s.setText("RANK", st->rank ? std::to_string(st->rank) : "-");
    s.setText("WON", std::to_string(st->wins));
    s.setText("LOST", std::to_string(races));
    s.setText("DISCONNECTS", std::to_string(races > 0 ? int(float(st->disconnects) / float(races) * 100.0f) : 0));
}

// --- FRIENDS ------------------------------------------------------------------

void SocialScreens::openFriends(play::FrontEndWindow& w, Context& c) {
    scene::UiScreen& s = w.screen();
    s.setVisible("GAMESPY", true);
    s.setText("WON_LABEL", line(kWins));
    s.setText("LOST_LABEL", line(kRaces));
    s.setText("PERCENT", "%");
    // The game's GAME line is empty on PC (docs); DETAILS is not offered yet.
    s.setText("GAME", "");
    for (const char* id : {"COUNTDOWN", "GAME_INFO_BUT", "GAME_INFO_TEXT", "FRIENDS_LIST_EMPTY"})
        s.setVisible(id, false);
    for (const char* id : {"M_STATE", "M_VOICE_ICON", "M_FRIEND_ICON"}) w.menus().follow(id, "M_FRIEND_NAME");
    refill_ = 0;
    askStats_ = true;
    asked_ = Asked::None;
    fillFriends(w, c);
    showStats(w, c);
}

void SocialScreens::fillFriends(play::FrontEndWindow& w, Context& c) {
    if (!c.friends) return;
    c.friends->tick();
    std::vector<std::string> names, states, voice, icons;
    std::vector<uint32_t> profiles;
    for (const net::online::Friend& f : c.friends->friends()) {
        if (askStats_ && c.stats) c.stats->ask(f.profile);
        names.push_back(f.nick.substr(0, 15));
        states.push_back(line(f.playing ? kPlaying : f.online ? kOnline : kOffline));
        voice.push_back("");
        icons.push_back(friendIcon(&f, true));
        profiles.push_back(f.profile);
    }
    if (!profiles.empty()) askStats_ = false;
    fillRows(w, "M_FRIEND_NAME", {"M_FRIEND_NAME", "M_STATE", "M_VOICE_ICON", "M_FRIEND_ICON"},
             {names, states, voice, std::vector<std::string>(profiles.size())}, icons, profiles);
    w.screen().setVisible("FRIENDS_LIST_EMPTY", profiles.empty());
    if (profiles.empty()) w.screen().setText("FRIENDS_LIST_EMPTY", line(kNoFriends));
    for (const char* id : {"SEL_BUT", "SEL_TEXT"}) w.screen().setVisible(id, !profiles.empty());
}

SocialScreens::Ask SocialScreens::stepFriends(play::FrontEndWindow& w, frontend::UiCode code,
                                              frontend::UiSounds& sounds, float seconds, Context& c) {
    using C = frontend::UiCode;
    refill_ += seconds;
    if (refill_ >= kRefillEvery) {
        refill_ = 0;
        fillFriends(w, c);
    }
    if (const uint32_t now = selectedRow(w, "M_FRIEND_NAME"); now && now != selected_) selected_ = now;
    showStats(w, c);
    if (code == C::Back) {
        sounds.play("CLICK");
        return {Ask::Kind::Back, "", 0};
    }
    if (code == C::Select && selected_ && !rows_.empty()) {
        sounds.play("CLICK");
        return {Ask::Kind::Options, "", selected_};
    }
    return {};
}

// --- a friend's options -----------------------------------------------------------

void SocialScreens::openFriendOptions(play::FrontEndWindow& w, Context& c) {
    asked_ = Asked::None;
    const net::online::Friend* f = c.friends ? c.friends->find(selected_) : nullptr;
    w.screen().setText("FRIEND_NAME", f ? f->nick.substr(0, 15) : "");
    std::vector<std::pair<std::string, size_t>> items;  // action, caption line
    if (f && f->requestPending) {
        items = {{"accept_request", kAcceptRequest}, {"decline_request", kDeclineRequest}};
    } else if (f && f->invitePending) {
        items = {{"accept_invite", kAcceptInvite}, {"decline_invite", kDeclineInvite}, {"remove_invite", kRemove}};
    } else if (f && f->requestSent) {
        items = {{"remove", kRemove}};
    } else if (f) {
        const bool ours = f->ip == c.gameIp && f->port == c.gamePort;
        if (f->joinable && !ours) items.push_back({"join", kJoin});
        if (!f->inviteSent && c.inSession && c.gameIp != 0 && !ours) items.push_back({"invite", kInvite});
        items.push_back({"remove", kRemove});
    }
    std::vector<std::string> captions;
    std::vector<frontend::MenuItem> menuItems;
    for (const auto& [action, caption] : items) {
        frontend::MenuItem item;
        item.action = action;
        menuItems.push_back(item);
        captions.push_back(line(caption));
    }
    w.screen().setMenuItems("MENU", captions);
    if (frontend::Menu* m = w.menus().find("MENU")) {
        m->setItems(menuItems);
        m->select(0);
    }
}

std::string SocialScreens::leaveQuestion(const Context& c) const {
    // Leaving for another game: the host ends the session for all, a client
    // leaves it; with none, progress may be lost.
    return line(!c.inSession ? kUnsaved : c.hosting ? kEndsSession : kLeaveSession);
}

SocialScreens::Ask SocialScreens::stepFriendOptions(play::FrontEndWindow& w, frontend::UiCode code,
                                                    frontend::UiSounds& sounds, Context& c) {
    using C = frontend::UiCode;
    if (code == C::Back) {
        sounds.play("CLICK");
        return {Ask::Kind::List, "", 0};
    }
    if (code != C::Select || !c.friends) return {};
    const frontend::Menu* m = w.menus().find("MENU");
    const frontend::MenuItem* item = m ? m->selectedItem() : nullptr;
    const net::online::Friend* f = c.friends->find(selected_);
    if (!item || !f) return {};
    sounds.play("CLICK");
    const std::string name = f->nick;
    const std::string& a = item->action;
    if (a == "accept_request") {
        const bool stranger = f->stranger;
        c.friends->answerRequest(selected_, true);
        if (stranger) {
            // Not one of ours yet: our request back?
            asked_ = Asked::SendRequest;
            return {Ask::Kind::Question, line(kSendRequest) + ": " + name + "?", 0};
        }
        return {Ask::Kind::List, "", 0};
    }
    if (a == "decline_request") {
        c.friends->answerRequest(selected_, false);
        return {Ask::Kind::List, "", 0};
    }
    if (a == "accept_invite") {
        asked_ = Asked::AcceptInvite;
        return {Ask::Kind::Question, leaveQuestion(c), 0};
    }
    if (a == "decline_invite") {
        c.friends->clearInvite(selected_);
        return {Ask::Kind::List, "", 0};
    }
    if (a == "remove_invite") {
        asked_ = Asked::RemoveInvite;
        return {Ask::Kind::Question, line(kRemove) + " " + name + "?", 0};
    }
    if (a == "join") {
        // A client goes without a question.
        if (c.inSession && !c.hosting) return {Ask::Kind::Join, "", selected_};
        asked_ = Asked::Join;
        return {Ask::Kind::Question, leaveQuestion(c), 0};
    }
    if (a == "invite") {
        c.friends->invite(selected_, c.location);
        return {Ask::Kind::List, "", 0};
    }
    if (a == "remove") {
        asked_ = Asked::Remove;
        return {Ask::Kind::Question, name + ": " + line(kRemoveAsk), 0};
    }
    return {};
}

SocialScreens::Ask SocialScreens::answered(bool yes, Context& c) {
    const Asked asked = asked_;
    asked_ = Asked::None;
    if (!c.friends) return {};
    switch (asked) {
        case Asked::SendRequest:
            if (yes) c.friends->sendRequest(selected_);
            return {Ask::Kind::List, "", 0};
        case Asked::AcceptInvite:
        case Asked::Join:
            if (!yes) return {};
            c.friends->clearInvite(selected_);
            return {Ask::Kind::Join, "", selected_};
        case Asked::Remove:
            if (!yes) return {};
            c.friends->remove(selected_);
            return {Ask::Kind::List, "", 0};
        case Asked::RemoveInvite:
            if (!yes) return {};
            c.friends->clearInvite(selected_);
            c.friends->remove(selected_);
            return {Ask::Kind::List, "", 0};
        case Asked::None:
            break;
    }
    return {};
}

// --- PLAYERS ------------------------------------------------------------------

void SocialScreens::openPlayers(play::FrontEndWindow& w, Context& c) {
    scene::UiScreen& s = w.screen();
    s.setText("WON_LABEL", line(kWins));
    s.setText("LOST_LABEL", line(kRaces));
    s.setText("PERCENT", "%");
    for (const char* id : {"COUNTDOWN", "NO_OTHER_PLAYERS"}) s.setVisible(id, false);
    for (const char* id : {"M_VOICE_ICON", "M_FRIEND_ICON"}) w.menus().follow(id, "M_PLAYER_NAME");
    refill_ = 0;
    fillPlayers(w, c);
    showStats(w, c);
}

void SocialScreens::fillPlayers(play::FrontEndWindow& w, Context& c) {
    std::vector<std::string> names, voice, icons;
    std::vector<uint32_t> profiles;
    for (const Player& p : c.players) {
        if (!p.profile || std::find(profiles.begin(), profiles.end(), p.profile) != profiles.end()) continue;
        if (c.stats && !c.stats->find(p.profile)) c.stats->ask(p.profile);
        names.push_back(p.name.substr(0, 15));
        voice.push_back("");
        icons.push_back(friendIcon(c.friends ? c.friends->find(p.profile) : nullptr, false));
        profiles.push_back(p.profile);
    }
    fillRows(w, "M_PLAYER_NAME", {"M_PLAYER_NAME", "M_VOICE_ICON", "M_FRIEND_ICON"},
             {names, voice, std::vector<std::string>(profiles.size())}, icons, profiles);
    w.screen().setVisible("NO_OTHER_PLAYERS", profiles.empty());
    if (profiles.empty()) w.screen().setText("NO_OTHER_PLAYERS", line(kNoPlayers));
    for (const char* id : {"SEL_BUT", "SEL_TEXT"}) w.screen().setVisible(id, !profiles.empty());
}

SocialScreens::Ask SocialScreens::stepPlayers(play::FrontEndWindow& w, frontend::UiCode code,
                                              frontend::UiSounds& sounds, float seconds, Context& c) {
    using C = frontend::UiCode;
    refill_ += seconds;
    if (refill_ >= kRefillEvery) {
        refill_ = 0;
        fillPlayers(w, c);
    }
    if (const uint32_t now = selectedRow(w, "M_PLAYER_NAME"); now && now != selected_) selected_ = now;
    showStats(w, c);
    if (code == C::Back) {
        sounds.play("CLICK");
        return {Ask::Kind::Back, "", 0};
    }
    // Options only for one not yet a friend (with no voice, the only item
    // is the friend request).
    if (code == C::Select && selected_ && !(c.friends && c.friends->find(selected_))) {
        sounds.play("CLICK");
        return {Ask::Kind::Options, "", selected_};
    }
    return {};
}

void SocialScreens::openPlayerOptions(play::FrontEndWindow& w, Context& c) {
    w.screen().setText("PLAYER_NAME", nameOf(c, selected_).substr(0, 15));
    std::vector<frontend::MenuItem> items;
    std::vector<std::string> captions;
    if (!(c.friends && c.friends->find(selected_))) {
        frontend::MenuItem item;
        item.action = "send";
        items.push_back(item);
        captions.push_back(line(kSendRequest));
    }
    w.screen().setMenuItems("MENU", captions);
    if (frontend::Menu* m = w.menus().find("MENU")) {
        m->setItems(items);
        m->select(0);
    }
}

SocialScreens::Ask SocialScreens::stepPlayerOptions(play::FrontEndWindow& w, frontend::UiCode code,
                                                    frontend::UiSounds& sounds, Context& c) {
    using C = frontend::UiCode;
    if (code == C::Back) {
        sounds.play("CLICK");
        return {Ask::Kind::List, "", 0};
    }
    if (code != C::Select) return {};
    const frontend::Menu* m = w.menus().find("MENU");
    const frontend::MenuItem* item = m ? m->selectedItem() : nullptr;
    if (!item || !c.friends) return {};
    sounds.play("CLICK");
    if (item->action == "send") c.friends->sendRequest(selected_);
    return {Ask::Kind::List, "", 0};
}

} // namespace engstrom

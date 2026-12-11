#include "net/online/friends.h"

// docs/formats/online.md, "Friends".

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace net::online {

namespace {

// The value after `|key|` in a buddy message, up to the next `|`.
std::string part(const std::string& message, const std::string& key) {
    const std::string tag = "|" + key + "|";
    size_t at = message.find(tag);
    if (at == std::string::npos) return {};
    at += tag.size();
    const size_t end = message.find('|', at);
    return message.substr(at, end == std::string::npos ? std::string::npos : end - at);
}

} // namespace

const Friend* FriendList::find(uint32_t profile) const {
    for (const Friend& f : friends_) {
        if (f.profile == profile) return &f;
    }
    return nullptr;
}

Friend& FriendList::record(uint32_t profile, bool stranger) {
    for (Friend& f : friends_) {
        if (f.profile == profile) return f;
    }
    Friend f;
    f.profile = profile;
    f.stranger = stranger;
    friends_.push_back(f);
    account_.askProfile(profile);
    return friends_.back();
}

void FriendList::drop(uint32_t profile) {
    friends_.erase(
        std::remove_if(friends_.begin(), friends_.end(), [&](const Friend& f) { return f.profile == profile; }),
        friends_.end());
}

void FriendList::readStatus(Friend& f, const std::string& message) {
    const int status = std::atoi(part(message, "s").c_str());
    f.online = status != 0;
    f.playing = status == 2;
    f.ip = 0;
    f.port = 0;
    f.session = 0;
    if (!parseLocation(part(message, "ls"), f.ip, f.port, f.session)) f.session = 0;
    f.joinable = f.playing && f.session != 0;
}

void FriendList::update() {
    for (const AccountConnection::BuddyMessage& m : account_.takeBuddyMessages()) {
        if (m.type == 2) {
            // `<reason>|signed|<signature>`: a signature of 32 characters.
            const size_t at = m.message.find("|signed|");
            if (at == std::string::npos) continue;
            const std::string sig = m.message.substr(at + 8);
            if (sig.size() != 32) continue;
            Friend& f = record(m.from, true);
            f.requestSig = sig;
            f.requestPending = true;
        } else if (m.type == 100) {
            readStatus(record(m.from, false), m.message);
        } else if (m.type == 101) {
            // Only invites to Juiced's own game.
            if (std::atoi(part(m.message, "p").c_str()) != kJuicedProduct) continue;
            Friend& f = record(m.from, true);
            if (!parseLocation(part(m.message, "l"), f.ip, f.port, f.session)) f.session = 0;
            f.invitePending = true;
        }
    }
    for (const auto& [profile, nick] : account_.takeProfileNames()) {
        for (Friend& f : friends_) {
            if (f.profile == profile) f.nick = nick;
        }
    }
}

void FriendList::sendRequest(uint32_t profile) {
    account_.addBuddy(profile);
    record(profile, true).requestSent = true;
}

void FriendList::answerRequest(uint32_t profile, bool accept) {
    Friend* f = nullptr;
    for (Friend& r : friends_) {
        if (r.profile == profile) f = &r;
    }
    if (!f) return;
    if (accept) account_.authorizeBuddy(profile, f->requestSig);
    f->requestPending = false;
    f->requestSig.clear();
    if (f->stranger) drop(profile);
}

void FriendList::remove(uint32_t profile) {
    account_.deleteBuddy(profile);
    drop(profile);
}

void FriendList::invite(uint32_t profile, const std::string& location) {
    account_.invite(profile, location);
    record(profile, true).inviteSent = true;
}

void FriendList::clearInvite(uint32_t profile) {
    for (Friend& f : friends_) {
        if (f.profile != profile) continue;
        f.invitePending = false;
        if (f.stranger) {
            drop(profile);
            return;
        }
    }
}

std::string FriendList::gameLocation(const std::string& gameName, uint32_t ip, uint16_t port, int session) {
    char text[96];
    std::snprintf(text, sizeof text, "%s://%u.%u.%u.%u:%u/?session=%d", gameName.c_str(), unsigned(ip >> 24),
                  unsigned(ip >> 16 & 255), unsigned(ip >> 8 & 255), unsigned(ip & 255), unsigned(port), session);
    return text;
}

bool FriendList::parseLocation(const std::string& location, uint32_t& ip, uint16_t& port, int& session) {
    const size_t scheme = location.find("://");
    if (scheme == std::string::npos) return false;
    unsigned a = 0, b = 0, c = 0, d = 0, p = 0;
    int n = 0;
    if (std::sscanf(location.c_str() + scheme + 3, "%u.%u.%u.%u:%u/?session=%d", &a, &b, &c, &d, &p, &n) != 6) {
        return false;
    }
    if (a > 255 || b > 255 || c > 255 || d > 255 || p > 65535) return false;
    ip = a << 24 | b << 16 | c << 8 | d;
    port = uint16_t(p);
    session = n;
    return true;
}

} // namespace net::online

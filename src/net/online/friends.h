#pragma once

// The player's friends (docs/formats/online.md, "Friends"): built from what
// the account server sends (each friend's status, friend requests, game
// invites), with the player's own requests, answers, removals and invites.
// The server sends no list as such: a friend appears with their first
// status, a stranger with their request or invite.

#include "net/online/accounts.h"

#include <cstdint>
#include <string>
#include <vector>

namespace net::online {

struct Friend {
    uint32_t profile = 0;
    std::string nick;  // asked of the server; empty until it answers
    bool online = false, playing = false;
    bool joinable = false;  // playing in a game (a session in the location)
    // The game they are in, from their location.
    uint32_t ip = 0;  // host order
    uint16_t port = 0;
    int session = 0;
    bool stranger = false;                  // known only by a request or an invite, not a friend
    bool requestPending = false;            // they asked to be our friend
    std::string requestSig;                 // the server's signature, sent back with the yes
    bool requestSent = false;               // we asked them
    bool invitePending = false;             // they invited us to their game
    bool inviteSent = false;                // we invited them
    int requestTicks = 0, inviteTicks = 0;  // ticks since (tick())
};

class FriendList {
public:
    explicit FriendList(AccountConnection& account) : account_(account) {}

    // Reads what the server sent.
    void update();
    // The original's tick, at each refill of the friends' window: a request
    // sent is forgotten (its record dropped) at the 10th, an invite sent at
    // its 10th.
    void tick();
    const std::vector<Friend>& friends() const { return friends_; }
    const Friend* find(uint32_t profile) const;

    void sendRequest(uint32_t profile);
    // Yes or no to a friend request; no sends nothing (the original's "block"
    // is the same no).
    void answerRequest(uint32_t profile, bool accept);
    void remove(uint32_t profile);
    // `location`: our game's (gameLocation).
    void invite(uint32_t profile, const std::string& location);
    void clearInvite(uint32_t profile);

    // Our status's location while playing: `juicedpc://<ip>:<port>/?session=<n>`
    // (0.0.0.0:0 with no address).
    static std::string gameLocation(const std::string& gameName, uint32_t ip, uint16_t port, int session);
    // A location read back; false when it is not one.
    static bool parseLocation(const std::string& location, uint32_t& ip, uint16_t& port, int& session);

private:
    Friend& record(uint32_t profile, bool stranger);
    void drop(uint32_t profile);
    void readStatus(Friend& f, const std::string& message);

    AccountConnection& account_;
    std::vector<Friend> friends_;
};

} // namespace net::online

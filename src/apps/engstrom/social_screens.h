#pragma once

// The online friends and players (docs/formats/front-end.md, "Friends and
// players"): FRIENDS (`online_friends`), a friend's options
// (`online_friend_options`), PLAYERS (`online_players`, the session's and
// the ones met before) and a player's options (`online_player_options`).
// Each list is filled again every second, with the selected one's stats
// under it.

#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "net/online/friends.h"
#include "net/online/online_stats.h"
#include "play/front_end_window.h"

#include <cstdint>
#include <string>
#include <vector>

namespace engstrom {

class SocialScreens {
public:
    explicit SocialScreens(const std::vector<std::string>& strings) : strings_(strings) {}

    struct Player {
        uint32_t profile = 0;
        std::string name;
    };
    // What the windows read and act on.
    struct Context {
        net::online::FriendList* friends = nullptr;
        net::online::OnlineStats* stats = nullptr;
        std::vector<Player> players;  // the session's others, then those met before
        // Our game (in an online session): its location for invites; whether
        // we host it; the address a friend's game must differ from.
        bool inSession = false, hosting = false;
        std::string location;
        uint32_t gameIp = 0;
        uint16_t gamePort = 0;
    };
    // What a step asks of the online screens.
    struct Ask {
        enum class Kind {
            None,
            Back,      // the window's BACK route
            Options,   // the selected one's options
            List,      // back to the list
            Question,  // a YES / NO box with `text`
            Join,      // join `profile`'s game
        };
        Kind kind = Kind::None;
        std::string text;
        uint32_t profile = 0;
    };

    void openFriends(play::FrontEndWindow& w, Context& c);
    Ask stepFriends(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds, float seconds,
                    Context& c);
    void openFriendOptions(play::FrontEndWindow& w, Context& c);
    Ask stepFriendOptions(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds, Context& c);

    void openPlayers(play::FrontEndWindow& w, Context& c);
    Ask stepPlayers(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds, float seconds,
                    Context& c);
    void openPlayerOptions(play::FrontEndWindow& w, Context& c);
    Ask stepPlayerOptions(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds, Context& c);

    // The YES / NO box answered.
    Ask answered(bool yes, Context& c);

private:
    enum class Asked { None, SendRequest, AcceptInvite, Join, Remove, RemoveInvite };
    std::string line(size_t n) const;
    std::string nameOf(const Context& c, uint32_t profile) const;
    void fillFriends(play::FrontEndWindow& w, Context& c);
    void fillPlayers(play::FrontEndWindow& w, Context& c);
    void fillRows(play::FrontEndWindow& w, const char* nameMenu, const std::vector<const char*>& menus,
                  const std::vector<std::vector<std::string>>& columns, const std::vector<std::string>& icons,
                  const std::vector<uint32_t>& profiles);
    void showStats(play::FrontEndWindow& w, const Context& c) const;
    uint32_t selectedRow(play::FrontEndWindow& w, const char* nameMenu) const;
    std::string leaveQuestion(const Context& c) const;

    const std::vector<std::string>& strings_;
    std::vector<uint32_t> rows_;  // the list's profiles, in its order
    uint32_t selected_ = 0;       // the selected one (kept through the refills)
    float refill_ = 0;
    bool askStats_ = false;  // the first fill asks every row's stats again
    Asked asked_ = Asked::None;
};

} // namespace engstrom

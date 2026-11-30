#pragma once

// Which windows are open and the moves between them (docs/formats/front-end.md,
// "Window managers"): a stack drawn bottom to top with only the top one
// updated, an overlay, a message box, and the selection each window keeps.
// A screen asks for a move; the navigator makes it at the start of the next
// step, the first move asked for in a step only.

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace frontend {

class Navigator {
public:
    enum class Move {
        SwitchTo,         // close everything, open the window (one step later)
        SwitchAfterExit,  // the same once the top window's exit transitions are done
        Open,             // on top of the others
        Close,            // the top window, and the overlay (as the game's)
        Replace,          // close the top window, open another
        Overlay,          // above the stack, updated with it
        CloseOverlay,     // the overlay alone
        Reopen,           // as SwitchTo, even when the window is already at the bottom (Engstrom's)
    };
    // Called as windows open and close (the owner builds and drops screens).
    std::function<void(const std::string& name)> onOpen, onClose;

    // Asks for a move; ignored when one is already waiting this step.
    void request(Move move, const std::string& name = {});
    bool pending() const { return move_.has_value(); }

    // Makes the waiting move. `exitDone` tells whether the top window's exit
    // transitions have finished (for SwitchAfterExit).
    void step(const std::function<bool()>& exitDone = {});

    const std::vector<std::string>& stack() const { return stack_; }
    std::string top() const { return stack_.empty() ? std::string() : stack_.back(); }
    const std::string& overlay() const { return overlay_; }
    // This step nothing in the stack is updated (the step a switch spends
    // before it happens, as in the game).
    bool frozen() const { return frozen_; }

    // A message box: a text and its choices, answered by the screen that
    // asked (its tag says which question it was).
    struct Message {
        enum class Choices { None, Ok, YesNo };
        std::string text;
        Choices choices = Choices::Ok;
        bool modal = false;  // the windows behind stop updating
        std::string tag;
    };
    void showMessage(Message message);
    void closeMessage();
    const Message* message() const { return message_ ? &*message_ : nullptr; }

    // The selection a window's menu had when it closed, given back when it
    // opens again.
    void remember(const std::string& window, const std::string& element, int selected);
    int recall(const std::string& window, const std::string& element, int fallback) const;

private:
    struct Request {
        Move move;
        std::string name;
        bool waited = false;  // a switch has spent its extra step
    };
    std::optional<Request> move_;
    std::vector<std::string> stack_;
    std::string overlay_;
    std::optional<Message> message_;
    bool frozen_ = false;
    std::map<std::string, std::map<std::string, int>> selections_;  // by lower-case window, element

    void closeAll();
    void open(const std::string& name);
    void closeTop();
    void closeOverlay();
};

} // namespace frontend

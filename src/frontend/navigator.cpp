#include "frontend/navigator.h"

#include "core/text.h"

namespace frontend {

void Navigator::request(Move move, const std::string& name) {
    if (move_) return;  // one move a step: the first asked for
    move_ = Request{move, name};
}

void Navigator::open(const std::string& name) {
    stack_.push_back(name);
    if (onOpen) onOpen(name);
}

void Navigator::closeTop() {
    if (stack_.empty()) return;
    const std::string name = stack_.back();
    stack_.pop_back();
    if (onClose) onClose(name);
    closeOverlay();
}

void Navigator::closeOverlay() {
    if (overlay_.empty()) return;
    const std::string name = overlay_;
    overlay_.clear();
    if (onClose) onClose(name);
}

void Navigator::closeAll() {
    // Every window, bottom to top, then the overlay.
    std::vector<std::string> closing;
    closing.swap(stack_);
    for (const std::string& name : closing) {
        if (onClose) onClose(name);
    }
    closeOverlay();
}

void Navigator::step(const std::function<bool()>& exitDone) {
    frozen_ = false;
    if (!move_) return;
    Request& pending = *move_;
    // The game spends one step before switching (nothing updates in it); a
    // switch after the exit waits for it.
    if ((pending.move == Move::SwitchTo || pending.move == Move::Reopen) && !pending.waited) {
        pending.waited = true;
        frozen_ = true;
        return;
    }
    if (pending.move == Move::SwitchAfterExit && exitDone && !exitDone()) return;  // ask again next step
    // The move is made now: a window opening may already ask for the next.
    const Request r = pending;
    move_.reset();
    const auto switchTo = [&] {
        // Nothing happens when the window is already at the bottom.
        if (r.move != Move::Reopen && !stack_.empty() && core::toLower(stack_.front()) == core::toLower(r.name)) return;
        closeAll();
        open(r.name);
    };
    switch (r.move) {
        case Move::SwitchTo:
        case Move::SwitchAfterExit:
        case Move::Reopen:
            switchTo();
            break;
        case Move::Open:
            open(r.name);
            break;
        case Move::Close:
            closeTop();
            break;
        case Move::Replace:
            closeTop();
            open(r.name);
            break;
        case Move::Overlay:
            if (!overlay_.empty() && onClose) onClose(overlay_);
            overlay_ = r.name;
            if (onOpen) onOpen(r.name);
            break;
        case Move::CloseOverlay:
            closeOverlay();
            break;
    }
}

void Navigator::showMessage(Message message) {
    message_ = std::move(message);
}

void Navigator::closeMessage() {
    message_.reset();
}

void Navigator::remember(const std::string& window, const std::string& element, int selected) {
    selections_[core::toLower(window)][core::toLower(element)] = selected;
}

int Navigator::recall(const std::string& window, const std::string& element, int fallback) const {
    const auto w = selections_.find(core::toLower(window));
    if (w == selections_.end()) return fallback;
    const auto e = w->second.find(core::toLower(element));
    return e == w->second.end() ? fallback : e->second;
}

} // namespace frontend

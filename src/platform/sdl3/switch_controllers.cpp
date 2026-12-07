#include "switch_controllers.h"

#ifdef __SWITCH__

#include "core/log.h"

#include <switch.h>

#include <cstdio>
#include <string>

namespace platform::switch_pads {
namespace {

constexpr int kSlots = 8;  // sdl3-nx's pads: HidNpadIdType_No1..No8

HidNpadIdType idOf(int slot) {
    return HidNpadIdType(HidNpadIdType_No1 + slot);
}

bool lone(u32 style, u32 tag) {
    return (style & tag) && !(style & HidNpadStyleTag_NpadJoyDual);
}

int attachedCount() {
    int n = 0;
    for (int s = 0; s < kSlots; ++s) n += attached(s) ? 1 : 0;
    return n;
}

std::string hex(u32 v) {
    char text[16];
    std::snprintf(text, sizeof text, "0x%x", unsigned(v));
    return text;
}

// The system's controller screen can be shown only from an application.
bool appletAllowed() {
    const AppletType type = appletGetAppletType();
    return type == AppletType_Application || type == AppletType_SystemApplication;
}

} // namespace

bool attached(int slot) {
    if (slot < 0 || slot >= kSlots) return false;
    if (hidGetNpadStyleSet(idOf(slot)) != 0) return true;
    return slot == 0 && hidGetNpadStyleSet(HidNpadIdType_Handheld) != 0;
}

bool sideways(int slot) {
    if (slot < 0 || slot >= kSlots) return false;
    const u32 style = hidGetNpadStyleSet(idOf(slot));
    return lone(style, HidNpadStyleTag_NpadJoyLeft) || lone(style, HidNpadStyleTag_NpadJoyRight);
}

bool pairSplittable() {
    if (hidGetNpadStyleSet(HidNpadIdType_Handheld) != 0) return false;  // on the console: one player's
    int pairs = 0, others = 0;
    for (int s = 0; s < kSlots; ++s) {
        const u32 style = hidGetNpadStyleSet(idOf(s));
        if (!style) continue;
        if (style & HidNpadStyleTag_NpadJoyDual) {
            ++pairs;
        } else {
            ++others;
        }
    }
    return pairs == 1 && others == 0;
}

bool arrange(int players) {
    if (attachedCount() >= players) return true;
    // The controller screen: "hold the Joy-Con sideways, press SL and SR".
    if (appletAllowed()) {
        HidLaControllerSupportArg arg;
        hidLaCreateControllerSupportArg(&arg);
        arg.hdr.player_count_min = s8(players);
        arg.hdr.player_count_max = s8(players);
        HidLaControllerSupportResultInfo info{};
        const Result rc = hidLaShowControllerSupport(&info, &arg);
        core::logInfo("switch pads: the controller screen " + hex(rc) + ", " + std::to_string(info.player_count) +
                      " players");
        // Shown: its answer stands (the players it set up; cancelled: none).
        // (The styles read straight after it may not have changed yet.)
        if (R_SUCCEEDED(rc)) return info.player_count >= players;
        if (rc == MAKERESULT(Module_Libnx, LibnxError_LibAppletBadExit)) return false;  // cancelled
    } else {
        core::logInfo("switch pads: no controller screen outside an application");
    }
    // It could not be shown: the one pair split, its right Joy-Con player 2's.
    if (players != 2 || !pairSplittable()) return false;
    for (int s = 0; s < kSlots; ++s) {
        if (!(hidGetNpadStyleSet(idOf(s)) & HidNpadStyleTag_NpadJoyDual)) continue;
        bool moved = false;
        HidNpadIdType dest = HidNpadIdType_No1;
        const Result rc =
            hidSetNpadJoyAssignmentModeSingleWithDestination(idOf(s), HidNpadJoyDeviceType_Right, &moved, &dest);
        core::logInfo("switch pads: pair " + std::to_string(s) + " split " + hex(rc) +
                      (moved ? ", right Joy-Con to " + std::to_string(int(dest)) : std::string()));
        return R_SUCCEEDED(rc);
    }
    return false;
}

void rejoin() {
    int left = -1, right = -1;
    for (int s = 0; s < kSlots; ++s) {
        const u32 style = hidGetNpadStyleSet(idOf(s));
        if (left < 0 && lone(style, HidNpadStyleTag_NpadJoyLeft)) left = s;
        if (right < 0 && lone(style, HidNpadStyleTag_NpadJoyRight)) right = s;
    }
    if (left < 0 || right < 0) return;
    hidSetNpadJoyAssignmentModeDual(idOf(left));
    hidSetNpadJoyAssignmentModeDual(idOf(right));
    const Result rc = hidMergeSingleJoyAsDualJoy(idOf(left), idOf(right));
    core::logInfo("switch pads: Joy-Cons " + std::to_string(left) + " and " + std::to_string(right) + " rejoined " +
                  hex(rc));
}

void logChanges() {
    static u32 last[kSlots + 1][2] = {};
    for (int s = 0; s <= kSlots; ++s) {
        const HidNpadIdType id = s < kSlots ? idOf(s) : HidNpadIdType_Handheld;
        const u32 style = hidGetNpadStyleSet(id), type = hidGetNpadDeviceType(id);
        if (style == last[s][0] && type == last[s][1]) continue;
        last[s][0] = style;
        last[s][1] = type;
        core::logInfo("switch pads: " + (s < kSlots ? "pad " + std::to_string(s) : std::string("handheld")) +
                      " style " + hex(style) + ", device type " + hex(type));
    }
}

} // namespace platform::switch_pads

#endif

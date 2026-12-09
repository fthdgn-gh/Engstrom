#include "net/network.h"

#include <mutex>

#if defined(_WIN32)
#include <winsock2.h>
#elif defined(__vita__)
#include <psp2/net/net.h>
#include <psp2/net/netctl.h>
#include <psp2/sysmodule.h>
#include <cstdlib>
#elif defined(__SWITCH__)
#include <switch.h>
#endif

namespace net {

bool startNetwork(std::string* error) {
    static std::mutex lock;
    static int state = 0;  // 0 not tried, 1 up, -1 failed
    static std::string why;
    std::lock_guard<std::mutex> guard(lock);
    if (state == 0) {
        state = 1;
#if defined(_WIN32)
        WSADATA data;
        if (WSAStartup(MAKEWORD(2, 2), &data) != 0) state = -1, why = "Winsock cannot start";
#elif defined(__vita__)
        // The network module, its memory (kept for the program's life), the
        // connection manager.
        if (sceSysmoduleLoadModule(SCE_SYSMODULE_NET) < 0) {
            state = -1, why = "the network module cannot load";
        } else {
            constexpr int kPool = 1024 * 1024;
            static void* pool = std::malloc(kPool);
            SceNetInitParam param{};
            param.memory = pool;
            param.size = kPool;
            param.flags = 0;
            // A failure here may only mean another part of the program started
            // it already; a network that is truly down shows at connecting.
            (void)sceNetInit(&param);
            (void)sceNetCtlInit();
        }
#elif defined(__SWITCH__)
        if (R_FAILED(socketInitializeDefault())) state = -1, why = "the network cannot start";
#endif
    }
    if (state < 0 && error) *error = why;
    return state > 0;
}

} // namespace net

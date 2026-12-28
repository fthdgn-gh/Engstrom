#include "net/network.h"

#include <mutex>

#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
#elif defined(__vita__)
#include <psp2/net/net.h>
#include <psp2/net/netctl.h>
#include <psp2/sysmodule.h>
#include <cstdlib>
#elif defined(__SWITCH__)
#include <switch.h>
#endif
#if !defined(_WIN32)
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#endif
#if defined(__PROSPERO__)
#include <cstdio>
// libSceNet's name lookup, which the SDK exports without a header; declared,
// and called with the resolver's own limits (0), as in the SDK's netdb.c.
extern "C" {
int sceNetInit(void);
int sceNetPoolCreate(const char* name, int size, int flags);
int sceNetPoolDestroy(int pool);
int sceNetResolverCreate(const char* name, int pool, int flags);
int sceNetResolverStartNtoa(int resolver, const char* host, in_addr* address, int timeout, int retries, int flags);
int sceNetResolverDestroy(int resolver);
}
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
#elif defined(__PROSPERO__)
        // (A failure may only mean it is up already: looking up a name tells.)
        (void)sceNetInit();
#elif defined(__SWITCH__)
        if (R_FAILED(socketInitializeDefault())) state = -1, why = "the network cannot start";
#endif
    }
    if (state < 0 && error) *error = why;
    return state > 0;
}

uint32_t lookUpIpv4(const std::string& host, std::string* error) {
    if (!startNetwork(error)) return 0;
#if defined(__PROSPERO__)
    in_addr address{};
    const char* step = "sceNetPoolCreate";
    const int pool = sceNetPoolCreate("engstrom_lookup", 32 * 1024, 0);
    int result = pool;
    if (pool >= 0) {
        step = "sceNetResolverCreate";
        const int resolver = result = sceNetResolverCreate("engstrom_lookup", pool, 0);
        if (resolver >= 0) {
            step = "sceNetResolverStartNtoa";
            result = sceNetResolverStartNtoa(resolver, host.c_str(), &address, 0, 0, 0);
            sceNetResolverDestroy(resolver);
        }
        sceNetPoolDestroy(pool);
    }
    if (result >= 0) return ntohl(address.s_addr);
    if (error) {
        char code[64];
        std::snprintf(code, sizeof code, " (%s: 0x%08X)", step, unsigned(result));
        *error = "cannot find " + host + code;
    }
    return 0;
#else
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* found = nullptr;
    if (getaddrinfo(host.c_str(), nullptr, &hints, &found) != 0 || !found) {
        if (error) *error = "cannot find " + host;
        return 0;
    }
    const uint32_t ip = ntohl(reinterpret_cast<const sockaddr_in*>(found->ai_addr)->sin_addr.s_addr);
    freeaddrinfo(found);
    return ip;
#endif
}

#if defined(__SWITCH__)
namespace {

// The console's connection (network byte order; zeros: none).
struct Connection {
    u32 address = 0, mask = 0, router = 0;
};

Connection connection() {
    static const bool ready = R_SUCCEEDED(nifmInitialize(NifmServiceType_User));
    Connection c;
    if (!ready || R_FAILED(nifmGetCurrentIpConfigInfo(&c.address, &c.mask, &c.router, nullptr, nullptr))) return {};
    return c;
}

} // namespace
#endif

uint32_t broadcastAddress() {
#if defined(__SWITCH__)
    if (const Connection c = connection(); c.address != 0 && c.mask != 0) return ntohl(c.address | ~c.mask);
#endif
    return 0xffffffffu;
}

uint32_t stayAwakeAddress() {
#if defined(__SWITCH__)
    return ntohl(connection().router);
#else
    return 0;
#endif
}

} // namespace net

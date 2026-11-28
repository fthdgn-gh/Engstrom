// What a Vita gives a C++20 program: the standard library parts the port
// uses, the memory budget, the CPU, SDL3. Writes ux0:data/engstrom-probe/
// probe.log (probe-ext.log: the extended-memory build), a line at a time (a crash leaves the lines before it), then
// shows a message box. docs/port/vita.md.

#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/power.h>

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <atomic>
#include <bit>
#include <charconv>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <future>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

// newlib's heap is one block of this size taken at start (default 128 MiB):
// all malloc can ever have. The extended budget is ~356 MiB of main memory.
#ifdef PROBE_EXTENDED_MEMORY
extern "C" {
int _newlib_heap_size_user = 320 * 1024 * 1024;
}
#endif

namespace {

const char* const kFolder = "ux0:data/engstrom-probe";
#ifdef PROBE_EXTENDED_MEMORY
const char* const kLogName = "probe-ext.log";
#else
const char* const kLogName = "probe.log";
#endif
FILE* logFile = nullptr;

const auto startTime = std::chrono::steady_clock::now();

void log(const std::string& line) {
    if (logFile) {
        std::fputs(line.c_str(), logFile);
        std::fputc('\n', logFile);
        std::fflush(logFile);
    }
}

// One check: its name, then OK with what it found, or FAIL with why.
void check(const char* name, const std::function<std::string()>& test) {
    std::string result;
    try {
        result = "OK    " + test();
    } catch (const std::exception& e) {
        result = std::string("FAIL  exception: ") + e.what();
    } catch (...) {
        result = "FAIL  unknown exception";
    }
    log(std::string(name) + ": " + result);
}

double secondsSince(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

void section(const char* name) { log(std::format("== {} (at {:.2f} s)", name, secondsSince(startTime))); }

// remove_all for the Vita, where deleting while a folder is open for listing
// breaks the listing: each folder's names are read first, then removed.
uintmax_t removeTree(const fs::path& path) {
    uintmax_t count = 0;
    if (fs::is_directory(fs::symlink_status(path))) {
        std::vector<fs::path> children;
        for (const fs::directory_entry& e : fs::directory_iterator(path)) children.push_back(e.path());
        for (const fs::path& child : children) count += removeTree(child);
    }
    if (fs::remove(path)) ++count;
    return count;
}

// Busy work a thread can do on its own core.
uint32_t spin(uint32_t rounds) {
    uint32_t x = 12345;
    for (uint32_t i = 0; i < rounds; ++i) x = x * 1664525u + 1013904223u;
    return x;
}

thread_local int threadLocalValue = 0;

void toolchain() {
    section("toolchain");
    log(std::format("__cplusplus {}, GCC {}", long(__cplusplus), __VERSION__));
#ifdef __GLIBCXX__
    log(std::format("libstdc++ {}", long(__GLIBCXX__)));
#endif
    log(std::format("sizeof(void*) {}, sizeof(long) {}, sizeof(size_t) {}", sizeof(void*), sizeof(long),
                    sizeof(size_t)));
}

void filesystem() {
    section("std::filesystem");
    const fs::path dir = fs::path(kFolder) / "fs-test";
    check("clear earlier runs", [&] { return std::format("{} removed", removeTree(dir)); });
    check("create_directories", [&] {
        fs::create_directories(dir / "a" / "b");
        return std::string(fs::is_directory(dir / "a" / "b") ? "made" : "not a directory after");
    });
    check("ofstream + file_size", [&] {
        std::ofstream(dir / "a" / "file.txt") << "hello vita";
        return std::format("{} bytes", fs::file_size(dir / "a" / "file.txt"));
    });
    check("ifstream", [&] {
        std::ifstream in(dir / "a" / "file.txt");
        std::string text;
        std::getline(in, text);
        return "read \"" + text + "\"";
    });
    check("directory_iterator", [&] {
        std::string names;
        for (const fs::directory_entry& e : fs::directory_iterator(dir / "a"))
            names += e.path().filename().string() + (e.is_directory() ? "/ " : " ");
        return names;
    });
    check("recursive_directory_iterator", [&] {
        int count = 0;
        for (const auto& e : fs::recursive_directory_iterator(dir)) {
            (void)e;
            ++count;
        }
        return std::format("{} entries", count);
    });
    check("rename", [&] {
        fs::rename(dir / "a" / "file.txt", dir / "a" / "moved.txt");
        return std::string(fs::exists(dir / "a" / "moved.txt") ? "moved" : "missing after");
    });
    check("last_write_time", [&] {
        auto t = fs::last_write_time(dir / "a" / "moved.txt");
        return std::format("{} ticks", static_cast<long long>(t.time_since_epoch().count()));
    });
    check("remove_all", [&] { return std::format("{} removed", fs::remove_all(dir)); });
    check("removeTree (names first, then remove)", [&] {
        uintmax_t n = removeTree(dir);
        return std::format("{} removed, {}", n, fs::exists(dir) ? "STILL THERE" : "gone");
    });
    check("current_path", [] { return fs::current_path().string(); });
    check("space(ux0:)", [] {
        fs::space_info s = fs::space("ux0:");
        return std::format("{} MiB free of {} MiB", s.available >> 20, s.capacity >> 20);
    });
    check("path ops", [] {
        fs::path p = fs::path("ux0:data/Juiced") / "tracks" / "x.dat";
        return std::format("parent {}, stem {}, ext {}", p.parent_path().string(), p.stem().string(),
                           p.extension().string());
    });
    for (const char* path : {"ur0:data/libshacccg.suprx", "ur0:data/external/libshacccg.suprx",
                             "ux0:data/libshacccg.suprx", "ux0:data/Juiced", "ux0:data/Engstrom"}) {
        check((std::string("exists ") + path).c_str(), [path] {
            std::error_code error;
            bool found = fs::exists(path, error);
            return std::string(found ? "yes" : "no") + (error ? " (" + error.message() + ")" : "");
        });
    }
}

void threads() {
    section("threads");
    check("hardware_concurrency", [] { return std::format("{}", std::thread::hardware_concurrency()); });
    check("std::thread x1 vs x3 vs x4", [] {
        const uint32_t rounds = 20'000'000;
        std::atomic<uint32_t> sink{0};
        auto run = [&](int n) {
            auto start = std::chrono::steady_clock::now();
            std::vector<std::thread> pool;
            for (int i = 0; i < n; ++i) pool.emplace_back([&] { sink += spin(rounds); });
            for (std::thread& t : pool) t.join();
            return secondsSince(start);
        };
        double one = run(1), three = run(3), four = run(4);
        return std::format("{:.3f} s, {:.3f} s, {:.3f} s (same work per thread; equal = parallel)", one, three,
                           four);
    });
    check("mutex + condition_variable", [] {
        std::mutex m;
        std::condition_variable cv;
        bool ready = false;
        std::thread t([&] {
            std::lock_guard lock(m);
            ready = true;
            cv.notify_one();
        });
        std::unique_lock lock(m);
        bool woke = cv.wait_for(lock, std::chrono::seconds(2), [&] { return ready; });
        lock.unlock();
        t.join();
        return std::string(woke ? "signalled" : "timed out");
    });
    check("std::async", [] { return std::format("{}", std::async(std::launch::async, [] { return 42; }).get()); });
    check("thread_local", [] {
        threadLocalValue = 1;
        int seen = -1;
        std::thread([&] { seen = threadLocalValue; }).join();
        return std::format("main 1, other thread sees {} (expect 0)", seen);
    });
    check("sleep_for 10 ms", [] {
        auto start = std::chrono::steady_clock::now();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        return std::format("{:.2f} ms", secondsSince(start) * 1000.0);
    });
}

void library() {
    section("library");
    check("std::format float", [] { return std::format("{:.3f} {:>6} {:#x}", 3.14159, "pad", 255); });
    check("to_chars / from_chars float", [] {
        char buffer[32];
        auto end = std::to_chars(buffer, buffer + sizeof buffer, 0.1f).ptr;
        float back = 0;
        std::from_chars(buffer, end, back);
        return std::string(buffer, end) + (back == 0.1f ? " round trip" : " DIFFERENT back");
    });
    check("exceptions", [] {
        try {
            throw std::runtime_error("thrown");
        } catch (const std::runtime_error& e) {
            return std::string("caught \"") + e.what() + "\"";
        }
    });
    check("steady_clock resolution", [] {
        auto a = std::chrono::steady_clock::now(), b = a;
        while (b == a) b = std::chrono::steady_clock::now();
        return std::format("{} ns", std::chrono::duration_cast<std::chrono::nanoseconds>(b - a).count());
    });
    // The physics runs on floats: these bits show whether the Vita's libm
    // rounds as the desktops' do (replays compare across machines).
    check("libm bits", [] {
        volatile float x = 1.234f, y = -0.567f;
        return std::format("sinf {:08x} cosf {:08x} atan2f {:08x} powf {:08x} sqrtf {:08x}",
                           std::bit_cast<uint32_t>(std::sin(float(x))), std::bit_cast<uint32_t>(std::cos(float(x))),
                           std::bit_cast<uint32_t>(std::atan2(float(y), float(x))),
                           std::bit_cast<uint32_t>(std::pow(float(x), 2.5f)),
                           std::bit_cast<uint32_t>(std::sqrt(float(x))));
    });
}

// How many `chunk`-sized kernel blocks of `type` the app can hold at once.
std::string blocks(SceKernelMemBlockType type, size_t chunk) {
    std::vector<SceUID> held;
    for (;;) {
        SceUID id = sceKernelAllocMemBlock("probe", type, chunk, nullptr);
        if (id < 0) break;
        held.push_back(id);
    }
    for (SceUID id : held) sceKernelFreeMemBlock(id);
    return std::format("{} MiB in {} KiB blocks", (held.size() * chunk) >> 20, chunk >> 10);
}

void memory() {
    section("memory");
    check("sceKernelGetFreeMemorySize", [] {
        SceKernelFreeMemorySizeInfo info{};
        info.size = sizeof info;
        int r = sceKernelGetFreeMemorySize(&info);
        return std::format("result {:#x}: user {} MiB, cdram {} MiB, phycont {} MiB", unsigned(r),
                           info.size_user >> 20, info.size_cdram >> 20, info.size_phycont >> 20);
    });
    check("malloc total (1 MiB pieces)", [] {
        std::vector<void*> held;
        while (void* p = std::malloc(1 << 20)) {
            std::memset(p, 1, 1 << 20);  // really touched
            held.push_back(p);
        }
        for (void* p : held) std::free(p);
        return std::format("{} MiB", held.size());
    });
    check("malloc largest single", [] {
        size_t low = 0, high = size_t(1) << 30;  // 1 GiB
        while (high - low > (1 << 20)) {
            size_t mid = low + (high - low) / 2;
            if (char* p = static_cast<char*>(std::malloc(mid))) {
                p[0] = 1;  // used: the compiler cannot drop the malloc
                p[mid - 1] = 1;
                asm volatile("" : : "r"(p) : "memory");
                std::free(p);
                low = mid;
            } else {
                high = mid;
            }
        }
        return std::format("{} MiB", low >> 20);
    });
    check("kernel USER_RW blocks", [] { return blocks(SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, 1 << 20); });
    check("kernel USER_CDRAM_RW blocks", [] { return blocks(SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, 1 << 20); });
    check("kernel USER_MAIN_PHYCONT_NC_RW blocks",
          [] { return blocks(SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_NC_RW, 1 << 20); });
}

void cpu() {
    section("cpu");
    check("clocks before", [] {
        return std::format("arm {} MHz, bus {}, gpu {}, xbar {}", scePowerGetArmClockFrequency(),
                           scePowerGetBusClockFrequency(), scePowerGetGpuClockFrequency(),
                           scePowerGetGpuXbarClockFrequency());
    });
    check("set arm 444 / gpu 222", [] {
        int a = scePowerSetArmClockFrequency(444), g = scePowerSetGpuClockFrequency(222);
        return std::format("results {:#x} {:#x}; now arm {} MHz, gpu {} MHz", unsigned(a), unsigned(g),
                           scePowerGetArmClockFrequency(), scePowerGetGpuClockFrequency());
    });
    check("one core, 20M rounds", [] {
        auto start = std::chrono::steady_clock::now();
        volatile uint32_t r = spin(20'000'000);
        (void)r;
        return std::format("{:.3f} s", secondsSince(start));
    });
}

void sdl() {
    section("SDL3");
    check("SDL_Init video+audio+gamepad", [] {
        bool ok = SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD);
        return std::format("{} {}; SDL {}, video {}, audio {}", ok ? "yes" : "no", ok ? "" : SDL_GetError(),
                           SDL_GetVersion(), SDL_GetCurrentVideoDriver() ? SDL_GetCurrentVideoDriver() : "-",
                           SDL_GetCurrentAudioDriver() ? SDL_GetCurrentAudioDriver() : "-");
    });
    check("gamepads", [] {
        int count = 0;
        SDL_JoystickID* ids = SDL_GetGamepads(&count);
        std::string names;
        for (int i = 0; i < count; ++i) {
            const char* name = SDL_GetGamepadNameForID(ids[i]);
            names += std::string(name ? name : "?") + "; ";
        }
        SDL_free(ids);
        return std::format("{} {}", count, names);
    });
    check("GPU drivers", [] {
        std::string names;
        for (int i = 0; i < SDL_GetNumGPUDrivers(); ++i) names += std::string(SDL_GetGPUDriver(i)) + " ";
        return names.empty() ? std::string("none") : names;
    });
    check("SDL_GetPrefPath", [] {
        char* p = SDL_GetPrefPath("Engstrom", "probe");
        std::string s = p ? p : SDL_GetError();
        SDL_free(p);
        return s;
    });
}

}  // namespace

int main(int, char**) {
    std::error_code error;
    fs::create_directories(kFolder, error);
    logFile = std::fopen((std::string(kFolder) + "/" + kLogName).c_str(), "w");
#ifdef PROBE_EXTENDED_MEMORY
    log("Engstrom Vita probe (extended memory, ATTRIBUTE2=12)");
#else
    log("Engstrom Vita probe (default memory)");
#endif
    toolchain();
    filesystem();
    threads();
    library();
    memory();
    cpu();
    sdl();
    section("done");
    if (logFile) std::fclose(logFile);

    const std::string done = std::string("Done. The log is ") + kFolder + "/" + kLogName;
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "Engstrom probe", done.c_str(), nullptr);
    SDL_Quit();
    sceKernelExitProcess(0);
    return 0;
}

#pragma once

// GET MODS' work, off the frame loop (docs/port/modding.md, "Getting
// mods"): the catalogs read, mods installed, updated and removed, one at a
// time on a thread of its own. The MODS screen shows `entries()` and asks
// for work; nothing here draws. A job may be stopped (`stop`), the screen
// waiting for `busy()` to end.

#include "net/catalog.h"
#include "net/mod_installer.h"

#include "core/thread.h"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

namespace play {

class ModDownloads {
public:
    // `settingsDir`: the user folder (ending in '/'); mods in its mods/,
    // work in its mod-downloads/. `portDir`: the port's folder (the
    // built-in catalogs, the trusted certificates).
    ModDownloads(std::string portDir, std::string settingsDir);
    ~ModDownloads();
    ModDownloads(const ModDownloads&) = delete;
    ModDownloads& operator=(const ModDownloads&) = delete;

    enum class State { Idle, Queued, Working, Failed };
    struct Entry {
        net::CatalogMod mod;
        net::Installed installed;
        net::Offer offer = net::Offer::Install;
        State state = State::Idle;
        int percent = 0;
        std::string error;  // (Failed) why, English
    };
    struct Source {
        std::string url, name;
        bool loading = true;
        std::string error;  // could not be read
        std::vector<Entry> entries;
    };

    // Reads every catalog again (what is installed too).
    void refresh();
    // Installs or updates (Install, Update) or removes (UpToDate) the mod
    // `index` of catalog `source`.
    void act(size_t source, size_t index);
    // Stops the job running and those waiting.
    void stop();

    std::vector<Source> sources() const;
    bool busy() const;
    // Mods installed, updated or removed since it was made.
    bool changed() const { return changed_; }
    // Counts changes to what sources() says: the screen draws again when it moves.
    unsigned generation() const { return generation_; }

private:
    void run();
    void load();
    void work(size_t source, const std::string& id);
    void touch() { ++generation_; }
    void recheck(Entry& e);

    std::string portDir_, settingsDir_;
    mutable std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<std::function<void()>> queue_;
    std::vector<Source> sources_;
    std::atomic<bool> stopping_{false}, quit_{false}, running_{false};
    std::atomic<bool> changed_{false};
    std::atomic<unsigned> generation_{0};
    core::Thread thread_;
};

} // namespace play

#include "play/mod_downloads.h"

#include "net/fetch.h"

#include "core/game_files.h"
#include "core/log.h"

#include <memory>

namespace play {

namespace {

constexpr uint64_t kMaxCatalog = 1024 * 1024;

} // namespace

ModDownloads::ModDownloads(std::string portDir, std::string settingsDir)
    : portDir_(std::move(portDir)), settingsDir_(std::move(settingsDir)) {
    thread_ = core::Thread([this] { run(); }, core::CoreUse::Background);
}

ModDownloads::~ModDownloads() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        quit_ = true;
        stopping_ = true;
        queue_.clear();
    }
    wake_.notify_all();
    thread_.join();
}

void ModDownloads::run() {
    for (;;) {
        std::function<void()> job;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            wake_.wait(lock, [&] { return quit_ || !queue_.empty(); });
            if (quit_) return;
            job = std::move(queue_.front());
            queue_.pop_front();
            running_ = true;
        }
        job();
        {
            std::lock_guard<std::mutex> lock(mutex_);
            running_ = false;
            if (queue_.empty()) stopping_ = false;
        }
        touch();
    }
}

void ModDownloads::refresh() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopping_ = false;
        sources_.clear();
        for (const std::string& url : net::catalogUrls(portDir_, settingsDir_)) {
            Source s;
            s.url = url;
            net::Url u;
            s.name = net::parseUrl(url, u) ? u.host : url;
            sources_.push_back(s);
        }
        queue_.push_back([this] { load(); });
    }
    touch();
    wake_.notify_all();
}

void ModDownloads::recheck(Entry& e) {
    e.installed = net::installedAt(settingsDir_ + "mods", e.mod.folder);
    e.offer = net::offerFor(e.mod, e.installed);
}

// The fetcher with the port's trusted certificates.
static std::unique_ptr<net::Fetcher> makeFetcher(const std::string& portDir, std::string* error) {
    const auto pem = core::GameFiles::readFile(portDir + "data/certs/cacert.pem");
    if (!pem) {
        if (error) *error = "the trusted certificates are missing (data/certs/cacert.pem)";
        return nullptr;
    }
    return net::httpsFetcher(std::string(pem->begin(), pem->end()), error);
}

void ModDownloads::load() {
    std::vector<std::string> urls;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const Source& s : sources_) urls.push_back(s.url);
    }
    std::string error;
    const std::unique_ptr<net::Fetcher> fetcher = makeFetcher(portDir_, &error);
    for (size_t i = 0; i < urls.size(); ++i) {
        Source got;
        got.url = urls[i];
        got.loading = false;
        std::string text;
        net::Catalog catalog;
        if (stopping_) {
            got.error = "stopped";
        } else if (!fetcher) {
            got.error = error;
        } else if (!net::fetchText(*fetcher, urls[i], kMaxCatalog, text, &got.error)) {
            core::logWarning("mods: catalog " + urls[i] + ": " + got.error);
        } else if (!net::parseCatalog(text, urls[i], catalog, &got.error)) {
            core::logWarning("mods: catalog " + urls[i] + ": " + got.error);
        } else {
            got.name = catalog.name;
            for (const std::string& w : catalog.warnings) core::logWarning("mods: catalog " + urls[i] + ": " + w);
            for (net::CatalogMod& m : catalog.mods) {
                Entry e;
                e.mod = std::move(m);
                recheck(e);
                got.entries.push_back(std::move(e));
            }
        }
        std::lock_guard<std::mutex> lock(mutex_);
        if (i < sources_.size() && sources_[i].url == got.url) {
            if (got.name.empty()) got.name = sources_[i].name;
            sources_[i] = std::move(got);
        }
        touch();
    }
}

void ModDownloads::act(size_t source, size_t index) {
    std::string id;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (source >= sources_.size() || index >= sources_[source].entries.size()) return;
        Entry& e = sources_[source].entries[index];
        if (e.state == State::Queued || e.state == State::Working) return;
        if (e.offer == net::Offer::ByHand || e.offer == net::Offer::NeedsNewer) return;
        e.state = State::Queued;
        e.error.clear();
        id = e.mod.id;
        stopping_ = false;
        queue_.push_back([this, source, id] { work(source, id); });
    }
    touch();
    wake_.notify_all();
}

void ModDownloads::work(size_t source, const std::string& id) {
    // The entry by id (the list may have been read again since).
    net::CatalogMod mod;
    net::Offer offer;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (source >= sources_.size()) return;
        Entry* e = nullptr;
        for (Entry& x : sources_[source].entries) {
            if (x.mod.id == id) e = &x;
        }
        if (!e) return;
        if (stopping_) {
            e->state = State::Idle;
            return;
        }
        e->state = State::Working;
        e->percent = 0;
        mod = e->mod;
        offer = e->offer;
    }
    touch();
    std::string error;
    bool ok = false;
    const std::unique_ptr<net::Fetcher> fetcher = makeFetcher(portDir_, &error);
    if (fetcher) {
        net::ModInstaller installer(*fetcher, settingsDir_ + "mods", settingsDir_ + "mod-downloads");
        if (offer == net::Offer::UpToDate) {
            ok = installer.remove(mod.folder, &error);
        } else {
            ok = installer.install(
                mod,
                [&](uint64_t done, uint64_t total) {
                    const int percent = total ? int(done * 100 / total) : 0;
                    {
                        std::lock_guard<std::mutex> lock(mutex_);
                        if (source < sources_.size()) {
                            for (Entry& x : sources_[source].entries) {
                                if (x.mod.id == id) x.percent = percent;
                            }
                        }
                    }
                    touch();
                    return !stopping_.load();
                },
                &error);
        }
    }
    if (ok) {
        changed_ = true;
        core::logInfo("mods: " + std::string(offer == net::Offer::UpToDate ? "removed " : "installed ") + mod.id + " " +
                      mod.version);
    } else {
        core::logWarning("mods: " + mod.id + ": " + error);
    }
    std::lock_guard<std::mutex> lock(mutex_);
    if (source >= sources_.size()) return;
    for (Entry& x : sources_[source].entries) {
        if (x.mod.id != id) continue;
        x.state = ok || error == "stopped" ? State::Idle : State::Failed;
        x.error = ok ? std::string() : error;
        recheck(x);
    }
}

void ModDownloads::stop() {
    std::lock_guard<std::mutex> lock(mutex_);
    stopping_ = true;
    for (Source& s : sources_) {
        for (Entry& e : s.entries) {
            if (e.state == State::Queued) e.state = State::Idle;
        }
    }
    queue_.clear();
    touch();
}

std::vector<ModDownloads::Source> ModDownloads::sources() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return sources_;
}

bool ModDownloads::busy() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return running_ || !queue_.empty();
}

} // namespace play

#include "play/music_tags.h"

#include "core/log.h"
#include "core/storage.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <vector>

namespace play {

namespace fs = std::filesystem;

namespace {

// A tag on one line of the file: no tabs, no line breaks.
std::string flat(std::string s) {
    for (char& c : s) {
        if (c == '\t' || c == '\n' || c == '\r') c = ' ';
    }
    return s;
}

std::vector<std::string> fields(const std::string& line) {
    std::vector<std::string> out;
    size_t start = 0;
    for (;;) {
        const size_t tab = line.find('\t', start);
        out.push_back(line.substr(start, tab == std::string::npos ? std::string::npos : tab - start));
        if (tab == std::string::npos) return out;
        start = tab + 1;
    }
}

} // namespace

MusicTags::MusicTags(std::string cacheFile) : file_(std::move(cacheFile)) {
    if (file_.empty()) return;
    std::ifstream in(fs::u8path(file_));
    // Each line: size, time, path, artist, title, tab-separated.
    for (std::string line; std::getline(in, line);) {
        const std::vector<std::string> f = fields(line);
        if (f.size() != 5) continue;
        Entry e;
        try {
            e.size = std::stoull(f[0]);
            e.time = std::stoll(f[1]);
        } catch (const std::exception&) {
            continue;
        }
        e.tags.artist = f[3];
        e.tags.title = f[4];
        entries_[f[2]] = e;
    }
}

MusicTags::~MusicTags() {
    save();
}

video::Tags MusicTags::get(const std::string& path) {
    const bool known = entries_.count(path) != 0;
    Entry& e = entries_[path];
    if (e.used) return e.tags;  // asked for already this run
    uint64_t size = 0;
    int64_t time = 0;
    if (core::storage::inTree(path)) {  // in a mod's zip: its size alone tells
        if (const auto file = core::storage::open(path)) size = file->size();
    } else {
        std::error_code ec;
        const fs::path p = fs::u8path(path);
        size = fs::file_size(p, ec);
        time = ec ? 0 : int64_t(fs::last_write_time(p, ec).time_since_epoch().count());
    }
    if (!known || e.size != size || e.time != time) {
        e.size = size;
        e.time = time;
        e.tags = video::readTags(path);
        e.tags.title = flat(e.tags.title);
        e.tags.artist = flat(e.tags.artist);
        changed_ = true;
    }
    e.used = true;
    return e.tags;
}

void MusicTags::save() {
    for (auto it = entries_.begin(); it != entries_.end();) {
        if (!it->second.used) {
            it = entries_.erase(it);
            changed_ = true;
        } else {
            ++it;
        }
    }
    if (!changed_ || file_.empty()) return;
    std::ostringstream out;
    for (const auto& [path, e] : entries_) {
        out << e.size << '\t' << e.time << '\t' << flat(path) << '\t' << e.tags.artist << '\t' << e.tags.title << '\n';
    }
    std::ofstream f(fs::u8path(file_), std::ios::binary);
    f << out.str();
    if (!f) core::logWarning("music: cannot write " + file_);
    changed_ = false;
}

} // namespace play

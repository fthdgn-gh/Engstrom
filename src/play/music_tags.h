#pragma once

// The tags of the soundtrack's added files (video::readTags), kept in a file
// of the player's folder (music-tags.txt) so that a run opens only the files
// new or changed since the last: a console's card is slow at opening many
// files, and every front end run (each MODS change) lists the music again.

#include "video/decoder.h"

#include <cstdint>
#include <map>
#include <string>

namespace play {

class MusicTags {
public:
    // Reads `cacheFile` (UTF-8; empty: none kept).
    explicit MusicTags(std::string cacheFile);
    // Written back when anything changed (save()).
    ~MusicTags();
    MusicTags(const MusicTags&) = delete;
    MusicTags& operator=(const MusicTags&) = delete;

    // The file's tags: kept ones while its size and time are the same, else
    // read from it.
    video::Tags get(const std::string& path);
    // Writes the cache when anything changed; a file not asked for this run
    // is dropped from it.
    void save();

private:
    struct Entry {
        uint64_t size = 0;
        int64_t time = 0;
        video::Tags tags;
        bool used = false;
    };
    std::string file_;
    std::map<std::string, Entry> entries_;  // by path
    bool changed_ = false;
};

} // namespace play

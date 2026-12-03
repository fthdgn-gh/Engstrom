#include "scene/track/shadow_atlas.h"

#include <algorithm>
#include <tuple>

namespace scene {

namespace {

constexpr uint32_t kPage = 2048;  // a page's width and greatest height, texels
constexpr uint32_t kGutter = 4;   // one block

// A map to place.
struct Entry {
    int32_t index;
    uint32_t width, height;
    const std::vector<uint8_t>* data;
};

uint64_t readBits(const uint8_t* p, int bytes) {
    uint64_t v = 0;
    for (int i = 0; i < bytes; ++i) v |= uint64_t(p[i]) << (8 * i);
    return v;
}

void writeBits(uint8_t* p, int bytes, uint64_t v) {
    for (int i = 0; i < bytes; ++i) p[i] = uint8_t(v >> (8 * i));
}

// A block of `in`'s palette whose texel (x, y) is `in`'s texel `pick(x, y)`
// (its index): exact, as both decode alike. DXT1: two colours, then 2-bit
// indices; DXT5: two alphas and 3-bit indices, then a DXT1 colour block.
template <class Pick>
void repeatBlock(uint8_t* out, const uint8_t* in, size_t blockBytes, Pick pick) {
    const auto remap = [&](uint8_t* o, const uint8_t* i, int bits, int bytes) {
        const uint64_t from = readBits(i, bytes);
        const uint64_t mask = (uint64_t(1) << bits) - 1;
        uint64_t to = 0;
        for (int y = 0; y < 4; ++y) {
            for (int x = 0; x < 4; ++x) {
                const auto [sx, sy] = pick(x, y);
                to |= ((from >> (bits * (4 * sy + sx))) & mask) << (bits * (4 * y + x));
            }
        }
        writeBits(o, bytes, to);
    };
    if (blockBytes == 16) {
        out[0] = in[0], out[1] = in[1];
        remap(out + 2, in + 2, 3, 6);
        out += 8, in += 8;
    }
    std::copy(in, in + 4, out);
    remap(out + 4, in + 4, 2, 4);
}

// One format's maps into pages: rows of maps, the tallest first.
void pack(gfx::Device& device, gfx::TextureFormat format, std::vector<Entry> entries,
          std::map<int32_t, ShadowAtlas::Place>& places, std::vector<gfx::TextureId>& pages, size_t& bytes) {
    const size_t blockBytes = format == gfx::TextureFormat::BC1 ? 8 : 16;
    std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) {
        return std::tie(b.height, b.width, a.index) < std::tie(a.height, a.width, b.index);
    });
    struct Placed {
        const Entry* entry;
        uint32_t x, y;  // the map's first texel
    };
    std::vector<Placed> page;
    uint32_t x = 0, y = 0, rowHeight = 0;
    const auto finish = [&] {
        if (page.empty()) return;
        const uint32_t used = y + rowHeight;
        uint32_t height = 8;
        while (height < used) height *= 2;
        const uint32_t pageBlocks = kPage / 4;
        std::vector<uint8_t> data(size_t(pageBlocks) * (height / 4) * blockBytes, 0);
        const auto at = [&](uint32_t bx, uint32_t by) { return &data[(size_t(by) * pageBlocks + bx) * blockBytes]; };
        const int p = int(pages.size());
        for (const Placed& m : page) {
            const uint32_t w = m.entry->width / 4, h = m.entry->height / 4, bx = m.x / 4, by = m.y / 4;
            const uint8_t* src = m.entry->data->data();
            const auto in = [&](uint32_t i, uint32_t j) { return src + (size_t(j) * w + i) * blockBytes; };
            for (uint32_t j = 0; j < h; ++j) {
                std::copy(in(0, j), in(0, j) + w * blockBytes, at(bx, by + j));
                repeatBlock(at(bx - 1, by + j), in(0, j), blockBytes, [](int, int y) { return std::pair(0, y); });
                repeatBlock(at(bx + w, by + j), in(w - 1, j), blockBytes, [](int, int y) { return std::pair(3, y); });
            }
            for (uint32_t i = 0; i < w; ++i) {
                repeatBlock(at(bx + i, by - 1), in(i, 0), blockBytes, [](int x, int) { return std::pair(x, 0); });
                repeatBlock(at(bx + i, by + h), in(i, h - 1), blockBytes, [](int x, int) { return std::pair(x, 3); });
            }
            const auto corner = [&](uint32_t ox, uint32_t oy, uint32_t i, uint32_t j, int sx, int sy) {
                repeatBlock(at(ox, oy), in(i, j), blockBytes, [=](int, int) { return std::pair(sx, sy); });
            };
            corner(bx - 1, by - 1, 0, 0, 0, 0);
            corner(bx + w, by - 1, w - 1, 0, 3, 0);
            corner(bx - 1, by + h, 0, h - 1, 0, 3);
            corner(bx + w, by + h, w - 1, h - 1, 3, 3);
            ShadowAtlas::Place& place = places[m.entry->index];
            place.page = p;
            place.scale[0] = float(m.entry->width) / float(kPage);
            place.scale[1] = float(m.entry->height) / float(height);
            place.offset[0] = float(m.x) / float(kPage);
            place.offset[1] = float(m.y) / float(height);
        }
        pages.push_back(device.createTexture(format, {{kPage, height, data.data(), data.size()}}));
        bytes += data.size();
        page.clear();
        x = y = rowHeight = 0;
    };
    for (const Entry& e : entries) {
        const uint32_t w = e.width + 2 * kGutter, h = e.height + 2 * kGutter;
        if (x + w > kPage) {
            y += rowHeight;
            x = rowHeight = 0;
        }
        if (y + h > kPage) finish();
        page.push_back({&e, x + kGutter, y + kGutter});
        x += w;
        rowHeight = std::max(rowHeight, h);
    }
    finish();
}

} // namespace

ShadowAtlas::~ShadowAtlas() {
    for (gfx::TextureId page : pages_) device_.destroyTexture(page);
}

void ShadowAtlas::build(const std::map<int32_t, assets::DdtTexture>& maps) {
    std::vector<Entry> dxt1, dxt5;
    for (const auto& [index, t] : maps) {
        if (t.levels.size() != 1) continue;
        const assets::DdtLevel& l = t.levels[0];
        const size_t blockBytes = t.format == assets::DdtFormat::Dxt1 ? 8 : 16;
        if (l.width % 4 || l.height % 4 || l.width == 0 || l.height == 0 || l.width + 2 * kGutter > kPage ||
            l.height + 2 * kGutter > kPage || l.data.size() < size_t(l.width / 4) * (l.height / 4) * blockBytes)
            continue;
        if (t.format == assets::DdtFormat::Dxt1) dxt1.push_back({index, l.width, l.height, &l.data});
        if (t.format == assets::DdtFormat::Dxt5) dxt5.push_back({index, l.width, l.height, &l.data});
    }
    pack(device_, gfx::TextureFormat::BC1, std::move(dxt1), places_, pages_, bytes_);
    pack(device_, gfx::TextureFormat::BC3, std::move(dxt5), places_, pages_, bytes_);
}

const ShadowAtlas::Place* ShadowAtlas::find(int32_t index) const {
    const auto it = places_.find(index);
    return it == places_.end() ? nullptr : &it->second;
}

} // namespace scene

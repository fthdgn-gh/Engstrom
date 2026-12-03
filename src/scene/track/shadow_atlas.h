#pragma once

// The track's shadow maps packed into a few large textures (docs/formats/
// track.md, "Merged draws"), so that objects with maps of their own can
// share one draw. The maps are DXT1 or DXT5, single-level and clamped, and
// the objects' second UVs stay within 0..1: a map keeps its blocks as they
// are, inside a gutter of one block whose texels repeat its edge texels (the
// edge block's palette, the edge texel's index), so bilinear filtering at
// its edges reads what clamping would. The picture is the same.

#include "assets/graphics/ddt_texture.h"
#include "gfx/device.h"

#include <cstdint>
#include <map>
#include <vector>

namespace scene {

class ShadowAtlas {
public:
    // Where a map went: its page, and its second UVs' place there
    // (uv * scale + offset).
    struct Place {
        int page = -1;
        float scale[2] = {1.0f, 1.0f};
        float offset[2] = {0.0f, 0.0f};
    };

    explicit ShadowAtlas(gfx::Device& device) : device_(device) {}
    ~ShadowAtlas();
    ShadowAtlas(const ShadowAtlas&) = delete;
    ShadowAtlas& operator=(const ShadowAtlas&) = delete;

    // Packs `maps` (by the track's shadow map index). Maps it cannot take
    // (other formats, more than one level, sides not of whole blocks) are
    // left out.
    void build(const std::map<int32_t, assets::DdtTexture>& maps);

    // Where map `index` went, or nullptr.
    const Place* find(int32_t index) const;
    gfx::TextureId page(int p) const { return pages_[size_t(p)]; }
    size_t pages() const { return pages_.size(); }
    size_t maps() const { return places_.size(); }
    size_t bytes() const { return bytes_; }

private:
    gfx::Device& device_;
    std::map<int32_t, Place> places_;
    std::vector<gfx::TextureId> pages_;
    size_t bytes_ = 0;
};

} // namespace scene

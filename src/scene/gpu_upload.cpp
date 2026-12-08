#include "scene/gpu_upload.h"

#include "assets/graphics/dds_texture.h"
#include "core/log.h"

#include <cstdint>
#include <cstring>
#include <utility>

namespace scene {

gfx::Sampler samplerFor(const assets::DdtTexture& t) {
    gfx::Sampler s;
    s.minFilter = t.minFilter == 1 ? gfx::Filter::Nearest : gfx::Filter::Linear;
    s.magFilter = t.magFilter == 1 ? gfx::Filter::Nearest : gfx::Filter::Linear;
    s.mipFilter = t.mipFilter == 1 ? gfx::Filter::Nearest : gfx::Filter::Linear;
    s.addressU = t.addressU == 3 ? gfx::AddressMode::Clamp : gfx::AddressMode::Wrap;
    s.addressV = t.addressV == 3 ? gfx::AddressMode::Clamp : gfx::AddressMode::Wrap;
    s.lodBias = t.lodBias;
    return s;
}

gfx::TextureId uploadTexture(gfx::Device& device, const assets::DdtTexture& t) {
    if (t.format == assets::DdtFormat::Unsupported || t.levels.empty()) return 0;
    gfx::TextureFormat format = gfx::TextureFormat::RGBA8;
    if (t.format == assets::DdtFormat::Dxt1) format = gfx::TextureFormat::BC1;
    if (t.format == assets::DdtFormat::Dxt5) format = gfx::TextureFormat::BC3;
    if (t.format == assets::DdtFormat::Dxt3) format = gfx::TextureFormat::BC2;

    std::vector<gfx::TextureLevel> levels;
    std::vector<std::vector<uint8_t>> converted;  // keeps RGBA copies alive until upload
    converted.reserve(t.levels.size());           // no reallocation: `levels` points into it
    for (const assets::DdtLevel& l : t.levels) {
        if (format == gfx::TextureFormat::RGBA8) {
            // Stored as B, G, R, A; X8R8G8B8 has no alpha.
            std::vector<uint8_t> rgba(l.data.size());
            for (size_t p = 0; p + 3 < l.data.size(); p += 4) {
                rgba[p] = l.data[p + 2];
                rgba[p + 1] = l.data[p + 1];
                rgba[p + 2] = l.data[p];
                rgba[p + 3] = t.format == assets::DdtFormat::X8R8G8B8 ? 255 : l.data[p + 3];
            }
            converted.push_back(std::move(rgba));
            levels.push_back({l.width, l.height, converted.back().data(), converted.back().size()});
        } else {
            levels.push_back({l.width, l.height, l.data.data(), l.data.size()});
        }
    }
    return device.createTexture(format, levels);
}

std::vector<gfx::Vertex> convertVertices(const std::vector<assets::VertexElement>& elements, uint32_t stride,
                                         uint32_t vertexCount, const uint8_t* data) {
    std::vector<gfx::Vertex> out(vertexCount);
    for (gfx::Vertex& v : out) {
        v = gfx::Vertex{};
        v.normal[1] = 1.0f;
        std::memset(v.colour, 255, sizeof v.colour);
    }
    for (const assets::VertexElement& e : elements) {
        for (uint32_t i = 0; i < vertexCount; ++i) {
            const uint8_t* src = data + size_t(i) * stride + e.offset;
            gfx::Vertex& v = out[i];
            if (e.usage == assets::VertexElement::Position && e.type == assets::VertexElement::Float3) {
                std::memcpy(v.position, src, 12);
            } else if (e.usage == assets::VertexElement::Normal && e.type == assets::VertexElement::Float3) {
                std::memcpy(v.normal, src, 12);
            } else if (e.usage == assets::VertexElement::TexCoord && e.type == assets::VertexElement::Float2 &&
                       e.usageIndex <= 1) {
                std::memcpy(e.usageIndex == 0 ? v.uv : v.uv2, src, 8);
            } else if (e.usage == assets::VertexElement::ColorUsage && e.type == assets::VertexElement::Color) {
                // D3DCOLOR is stored as B, G, R, A bytes.
                v.colour[0] = src[2];
                v.colour[1] = src[1];
                v.colour[2] = src[0];
                v.colour[3] = src[3];
            }
        }
    }
    return out;
}

gfx::TextureId uploadDds(gfx::Device& device, const std::vector<uint8_t>& data, const std::string& name,
                         bool topLevelOnly) {
    const assets::DdsTexture t = assets::parseDds(data, name);
    const bool block = t.format == assets::DdtFormat::Dxt1 || t.format == assets::DdtFormat::Dxt3 ||
                       t.format == assets::DdtFormat::Dxt5;
    const bool argb = t.format == assets::DdtFormat::A8R8G8B8 || t.format == assets::DdtFormat::X8R8G8B8;
    if (t.faces.size() != 1 || t.faces[0].empty() || (!block && !argb)) {
        core::logWarning(name + ": not a DXT1/3/5 or 32-bit 2D texture");
        return 0;
    }
    const size_t count = topLevelOnly ? 1 : t.faces[0].size();
    std::vector<gfx::TextureLevel> levels;
    if (argb) {
        // B, G, R, A bytes to R, G, B, A (the procedural textures).
        std::vector<std::vector<uint8_t>> rgba;
        rgba.reserve(count);
        for (size_t i = 0; i < count; ++i) {
            const assets::DdtLevel& l = t.faces[0][i];
            std::vector<uint8_t> px(l.data.begin(), l.data.end());
            for (size_t k = 0; k + 3 < px.size(); k += 4) {
                std::swap(px[k], px[k + 2]);
                if (t.format == assets::DdtFormat::X8R8G8B8) px[k + 3] = 255;
            }
            rgba.push_back(std::move(px));
            levels.push_back({l.width, l.height, rgba.back().data(), rgba.back().size()});
        }
        return device.createTexture(gfx::TextureFormat::RGBA8, levels);
    }
    for (size_t i = 0; i < count; ++i) {
        const assets::DdtLevel& l = t.faces[0][i];
        levels.push_back({l.width, l.height, l.data.data(), l.data.size()});
    }
    return device.createTexture(t.format == assets::DdtFormat::Dxt1   ? gfx::TextureFormat::BC1
                                : t.format == assets::DdtFormat::Dxt3 ? gfx::TextureFormat::BC2
                                                                      : gfx::TextureFormat::BC3,
                                levels);
}

} // namespace scene

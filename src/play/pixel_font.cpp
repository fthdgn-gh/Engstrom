#include "play/pixel_font.h"

#include <cctype>
#include <cstdint>
#include <cstring>
#include <map>
#include <vector>

namespace play {

namespace {

// Glyphs as 7 rows of 5, top to bottom ('#' = lit); an eighth row for a
// descender (g, j, p, q, y, the comma).
const std::map<char, const char*> kGlyphs = {
    {'0', ".###.#...##..###.#.###..##...#.###."},      {'1', "..#...##....#....#....#....#...###."},
    {'2', ".###.#...#....#...#...#...#...#####"},      {'3', "#####...#...#.....#.....##...#.###."},
    {'4', "...#...##..#.#.#..#.#####...#....#."},      {'5', "######....####.....#....##...#.###."},
    {'6', "..##..#...#....####.#...##...#.###."},      {'7', "#####....#...#...#...#....#....#..."},
    {'8', ".###.#...##...#.###.#...##...#.###."},      {'9', ".###.#...##...#.####....#...#..##.."},
    {'A', ".###.#...##...#######...##...##...#"},      {'B', "####.#...##...#####.#...##...#####."},
    {'C', ".###.#...##....#....#....#...#.###."},      {'D', "###..#..#.#...##...##...##..#.###.."},
    {'E', "######....#....####.#....#....#####"},      {'F', "######....#....####.#....#....#...."},
    {'G', ".###.#...##....#.####...##...#.####"},      {'H', "#...##...##...#######...##...##...#"},
    {'I', ".###...#....#....#....#....#...###."},      {'J', "..###...#....#....#....#.#..#..##.."},
    {'K', "#...##..#.#.#..##...#.#..#..#.#...#"},      {'L', "#....#....#....#....#....#....#####"},
    {'M', "#...###.###.#.##.#.##...##...##...#"},      {'N', "#...##...###..##.#.##..###...##...#"},
    {'O', ".###.#...##...##...##...##...#.###."},      {'P', "####.#...##...#####.#....#....#...."},
    {'Q', ".###.#...##...##...##.#.##..#..##.#"},      {'R', "####.#...##...#####.#.#..#..#.#...#"},
    {'S', ".#####....#.....###.....#....#####."},      {'T', "#####..#....#....#....#....#....#.."},
    {'U', "#...##...##...##...##...##...#.###."},      {'V', "#...##...##...##...##...#.#.#...#.."},
    {'W', "#...##...##...##.#.##.#.##.#.#.#.#."},      {'X', "#...##...#.#.#...#...#.#.#...##...#"},
    {'Y', "#...##...#.#.#...#....#....#....#.."},      {'Z', "#####....#...#...#...#...#....#####"},
    {':', "......##...##.........##...##......"},      {'.', ".........................##...##..."},
    {'/', ".........#...#...#...#...#........."},      {'-', "...............#####..............."},
    {'!', "..#....#....#....#....#.........#.."},      {'+', ".......#....#..#####..#....#......."},
    {'a', "...........###.....#.#####...#.####"},      {'b', "#....#....#.##.##..##...##...#####."},
    {'c', "...........###.#....#....#...#.###."},      {'d', "....#....#.##.##..###...##...#.####"},
    {'e', "...........###.#...#######.....###."},      {'f', "..##..#..#.#...###...#....#....#..."},
    {'g', "...........#####...##...#.####....#.###."}, {'h', "#....#....#.##.##..##...##...##...#"},
    {'i', "..#........##....#....#....#...###."},      {'j', "...#........##....#....#....#.#..#..##.."},
    {'k', "#....#....#..#.#.#..##...#.#..#..#."},      {'l', ".##....#....#....#....#....#...###."},
    {'m', "..........##.#.#.#.##.#.##...##...#"},      {'n', "..........#.##.##..##...##...##...#"},
    {'o', "...........###.#...##...##...#.###."},      {'p', "..........####.#...##...#####.#....#...."},
    {'q', "...........#####...##...#.####....#....#"}, {'r', "..........#.##.##..##....#....#...."},
    {'s', "...........###.#.....###.....#####."},      {'t', ".#....#...###...#....#....#..#..##."},
    {'u', "..........#...##...##...##..##.##.#"},      {'v', "..........#...##...##...#.#.#...#.."},
    {'w', "..........#...##...##.#.##.#.#.#.#."},      {'x', "..........#...#.#.#...#...#.#.#...#"},
    {'y', "..........#...##...##...#.####....#.###."}, {'z', "..........#####...#...#...#...#####"},
    {'\\', ".....#.....#.....#.....#.....#....."},     {'_', "..............................#####"},
    {'(', "...#...#...#....#....#.....#.....#."},      {')', ".#.....#.....#....#....#...#...#..."},
    {'[', ".###..#....#....#....#....#....###."},      {']', ".###....#....#....#....#....#..###."},
    {'\'', "..#....#...#......................."},     {'"', ".#.#..#.#.........................."},
    {',', "..........................##....#...#..."}, {';', "......##...##........##....#...#..."},
    {'?', ".###.#...#....#...#...#.........#.."},      {'=', "..........#####.....#####.........."},
    {'<', "...#...#...#...#.....#.....#.....#."},      {'>', ".#.....#.....#.....#...#...#...#..."},
    {'%', "##...##..#...#...#...#...#..##...##"},      {'#', ".#.#..#.#.#####.#.#.#####.#.#..#.#."},
    {'&', ".##..#..#.#.#...#...#.#.##..#..##.#"},      {'*', ".......#..#.#.#.###.#.#.#..#......."},
    {'@', ".###.#...#....#.##.##.#.##.#.#.###."},      {'$', "..#...#####.#...###...#.#####...#.."},
    {'~', "...........#...#.#.#...#..........."},      {'`', ".#.....#..........................."},
    {'{', "...##..#....#...#.....#....#.....##"},      {'}', "##.....#....#.....#...#....#..##..."},
    {'|', "..#....#....#....#....#....#....#.."},      {'^', "..#...#.#.#...#...................."},
};

constexpr int kCell = 8, kColumns = 16, kRows = 6;  // ASCII 32..127
constexpr float kAdvance = 6.0f;                    // glyph width plus spacing, in font pixels

} // namespace

PixelFont::PixelFont(gfx::Device& device) : device_(device) {
    const int w = kCell * kColumns, h = kCell * kRows;
    std::vector<uint8_t> rgba(size_t(w * h * 4), 0);
    for (const auto& [ch, rows] : kGlyphs) {
        const size_t n = std::strlen(rows);
        if (n != 35 && n != 40) continue;  // a malformed entry stays blank
        const int index = ch - 32, cx = (index % kColumns) * kCell, cy = (index / kColumns) * kCell;
        for (int y = 0; y < int(n / 5); ++y) {
            for (int x = 0; x < 5; ++x) {
                if (rows[y * 5 + x] != '#') continue;
                uint8_t* p = &rgba[size_t(((cy + y) * w + cx + x) * 4)];
                p[0] = p[1] = p[2] = p[3] = 255;
            }
        }
    }
    atlas_ = device.createTexture(gfx::TextureFormat::RGBA8, {{uint32_t(w), uint32_t(h), rgba.data(), rgba.size()}});

    // A unit quad, y down as HUD units are; its UVs cover one glyph cell.
    std::vector<gfx::Vertex> v(4);
    const float corners[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    for (int i = 0; i < 4; ++i) {
        v[size_t(i)] = gfx::Vertex{};
        v[size_t(i)].position[0] = corners[i][0];
        v[size_t(i)].position[1] = corners[i][1];
        v[size_t(i)].uv[0] = corners[i][0];
        v[size_t(i)].uv[1] = corners[i][1];
        std::memset(v[size_t(i)].colour, 255, sizeof v[size_t(i)].colour);
    }
    quad_ = device.createMesh(v, {0, 1, 2, 0, 2, 3});
}

PixelFont::~PixelFont() {
    device_.destroyMesh(quad_);
    device_.destroyTexture(atlas_);
}

void PixelFont::quad(gfx::Device& device, float x, float y, float w, float h, gfx::TextureId texture,
                     const float uvScale[2], const float uvOffset[2], const float colour[4]) const {
    // HUD units (720 high, y down) to clip space (-1..1, y up).
    const float sx = 2.0f / (720.0f * device.frameAspect()), sy = 2.0f / 720.0f;
    gfx::DrawCall call;
    call.mesh = quad_;
    call.indexCount = 6;
    call.texture = texture;
    call.sampler = {gfx::Filter::Nearest, gfx::Filter::Nearest, gfx::Filter::Nearest, gfx::AddressMode::Clamp,
                    gfx::AddressMode::Clamp};
    call.shading = gfx::Shading::Unlit;
    call.blend = gfx::BlendMode::AlphaBlend;
    call.overlay = true;
    call.fog = false;
    call.uvScale[0] = uvScale[0];
    call.uvScale[1] = uvScale[1];
    call.uvOffset[0] = uvOffset[0];
    call.uvOffset[1] = uvOffset[1];
    std::memcpy(call.tint, colour, sizeof call.tint);
    call.model = core::Mat4::identity();
    call.model.m[0] = w * sx;
    call.model.m[3] = x * sx - 1.0f;
    call.model.m[5] = -h * sy;
    call.model.m[7] = 1.0f - y * sy;
    device.draw(call);
}

void PixelFont::draw(gfx::Device& device, const std::string& text, float x, float y, float size, const float colour[4],
                     Case letters) const {
    const float pixel = size / 7.0f;
    const float scale[2] = {1.0f / kColumns, 1.0f / kRows};
    for (char raw : text) {
        const char ch = letters == Case::Upper ? char(std::toupper(static_cast<unsigned char>(raw))) : raw;
        if (ch > ' ' && ch < 127) {
            const int index = ch - 32;
            const float offset[2] = {float(index % kColumns) / kColumns, float(index / kColumns) / kRows};
            quad(device, x, y, pixel * kCell, pixel * kCell, atlas_, scale, offset, colour);
        }
        x += pixel * kAdvance;
    }
}

void PixelFont::rect(gfx::Device& device, float x, float y, float width, float height, const float colour[4]) const {
    const float one[2] = {1, 1}, zero[2] = {0, 0};
    quad(device, x, y, width, height, 0, one, zero, colour);
}

float PixelFont::width(const std::string& text, float size) {
    return text.empty() ? 0.0f : (float(text.size()) * kAdvance - 1.0f) * size / 7.0f;
}

} // namespace play

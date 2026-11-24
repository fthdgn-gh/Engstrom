#pragma once

// Track files. Format: docs/formats/track.md
//
//   tracks/<Track>.dat           archive: <track>.tdf, and per route
//                                <track>_<route>.d8w (textures) and .d8m (materials)
//   tracks/<Track>/<track>.d8t   texture pool shared by all routes
//   tracks/<Track>/<track>_<layer>.d8g   geometry layers named by the .tdf

#include "assets/car/collision_shape.h"
#include "assets/graphics/d8m_mesh.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace assets {

// --- .tdf: which files each route loads --------------------------------------

struct TrackFileEntry {
    uint32_t conditions = 0;  // bit mask of lighting/weather states that load the file; 0 = always
    uint32_t mask2 = 0;       // second bit mask; meaning open
    std::string name;         // "<layer>.lyr" (geometry) or "<name>.dlh"
};

struct TrackRoute {
    std::string world;  // "campbell_R1.wld": names the route's .d8w and .d8m
    std::vector<TrackFileEntry> files;
};

struct TrackDefinition {
    std::string name;
    std::vector<TrackRoute> routes;
};

TrackDefinition parseTdf(const std::vector<uint8_t>& data, const std::string& name);

// --- .d8w: the route's textures in the .d8t pool --------------------------------

struct TrackTexture {
    uint32_t offset = 0;               // in the .d8t pool
    uint32_t size = 0;                 // bytes of level data (padded to 256)
    std::array<uint8_t, 44> header{};  // a .ddt header: header + pool bytes form a .ddt file
    uint32_t run = 0;                  // which run of its directory it is in
};

// Reads a texture directory: the start of a .d8w (into the .d8t pool), or a
// whole .shd (shadow maps, into the _shadowMaps.txb pool).
std::vector<TrackTexture> parseTrackTextures(const std::vector<uint8_t>& data, const std::string& name);

// The shadow-map sets after a .d8w's texture directory, one per time of day
// ("shad_morn", "shad_noon", "shad_eve", "shad_night"). Each maps every
// instance of the route's layers, counted through all .lyr entries of the
// .tdf in order (objects, then their instances), to a shadow map in
// <track>_<set>.shd, or -1 for none. The tables carry no length, hence
// `instanceCount`. The data after the last set is not decoded yet.
struct ShadowSet {
    std::string name;
    std::vector<int32_t> shadowMaps;  // per instance
};

std::vector<ShadowSet> parseShadowSets(const std::vector<uint8_t>& d8w, size_t instanceCount, const std::string& name);

// --- route material table (<track>_<route>.d8m, not a mesh) ---------------------

struct TrackMaterial {
    uint32_t program = 0;                          // material program id (material-programs.md)
    std::vector<std::vector<uint8_t>> properties;  // raw values in slot order
    std::vector<int32_t> textures;                 // per texture slot: index into the route's textures
};

struct TrackMaterials {
    std::vector<TrackMaterial> materials;
    // Layer objects name materials through this table: materials[remap[i]];
    // -1 marks an unused entry.
    std::vector<int32_t> remap;
};

TrackMaterials parseTrackMaterials(const std::vector<uint8_t>& data, const std::string& name);

// --- .d8g: a geometry layer ------------------------------------------------------

struct LayerObject {
    uint32_t material = 0;  // index into TrackMaterials::remap
    float sphere[5] = {};   // centre x, y, z, 1, radius (cm)
    // Three (near^2, far^2) distance ranges; the game keeps the middle one and
    // clears the outer ones unless the layer's load flags ask for them.
    float ranges[6] = {};
    Primitive primitive = Primitive::TriangleStrip;
    bool indexed = true;  // false: no index buffer (sprites, splines)
    std::vector<VertexElement> elements;
    uint32_t stride = 0;
    uint32_t vertexCount = 0;
    std::vector<uint8_t> vertices;
    std::vector<uint16_t> indices;
    std::vector<std::array<float, 16>> instances;  // placements; translation in elements 3, 7, 11
};

std::vector<LayerObject> parseD8g(const std::vector<uint8_t>& data, const std::string& name);

// --- .dlh: node hierarchies (sky, lights, dynamic objects) ---------------------------

// A marker node's shape: kind 1 a box between two corners,
// kind 2 a sphere, both in the node's own frame.
struct DlhMarker {
    enum Kind : uint32_t { Box = 1, Sphere = 2 };
    uint32_t kind = 0;
    float min[3] = {}, max[3] = {};  // Box
    float centre[3] = {};            // Sphere
    float radius = 0;
};

struct DlhNode {
    // Mesh, Group and Spline are certain; 3, 4 and 6 are named from the
    // nodes' names in all 107 files (docs/formats/track.md): lights (with
    // LIGHTFLARE settings), effect references ("effect_steam": an effect
    // from effectsdefs placed there) and markers (crowds, cruise-mode moves,
    // tunnel and reverb zones).
    enum Type : uint32_t { Mesh = 1, Group = 2, Light = 3, EffectRef = 4, Spline = 5, Marker = 6 };
    uint32_t type = 0;
    std::string name;
    std::optional<D8mMesh> mesh;  // Mesh nodes: groups name materials by D8mGroup::materialIndex
    std::vector<uint8_t> data;    // types 3 and 4: their fields, undecoded
    DlhMarker marker;             // Marker nodes
    // Knock-over props (the 8 nodes with a PHYSICS key, Southside Beach):
    // the collision meshes of their dynamic object (trailer bits 0 and 1:
    // the mesh it collides with and the one others hit).
    std::optional<CollisionShape> collider, collidee;
    // Spline nodes (paths of moving objects, e.g. the blimp): three points
    // (x, y, z) per knot: the knot, its in handle and its out handle
    // (scene::SplinePath).
    bool closed = false;
    std::vector<std::array<float, 9>> knots;
    std::string properties;  // "KEY = value" lines, e.g. TIME_OF_DAY = NOON
};

struct DlhPlacement {
    std::array<float, 16> matrix{};  // world placement (not relative to the parent); translation in elements 3, 7, 11
    uint32_t node = 0;               // index into DlhFile::nodes
    std::vector<DlhPlacement> children;
};

struct DlhFile {
    std::vector<DlhNode> nodes;
    std::vector<DlhPlacement> roots;
};

// Throws core::ParseError on nodes with extra blocks (trailer flags 1/2,
// probably collision hulls), which occur in two files.
DlhFile parseDlh(const std::vector<uint8_t>& data, const std::string& name);

} // namespace assets

#include "assets/car/boh_model.h"

#include "core/byte_reader.h"
#include "core/text.h"

#include <cstdint>

namespace assets {

bool BohNode::isAttachmentPoint() const {
    return type == Type::Mesh && core::toLower(mesh) == "none";
}

namespace {

BohNode readNode(core::ByteReader& r, int depth) {
    if (depth > 64) r.fail("hierarchy deeper than 64 levels");
    BohNode n;
    n.name = r.fixedString(32);
    for (float& v : n.matrix) v = r.f32();
    const uint32_t type = r.u32();
    if (type == uint32_t(BohNode::Type::Mesh)) {
        n.type = BohNode::Type::Mesh;
        n.mesh = r.fixedString(32);
    } else if (type == uint32_t(BohNode::Type::Light)) {
        n.type = BohNode::Type::Light;
        const uint32_t length = r.u32();
        const std::vector<uint8_t> bytes = r.bytes(length);
        core::forEachKeyValue(std::string(bytes.begin(), bytes.end()),
                              [&](const std::string& key, const std::string& value) { n.light[key] = value; });
    } else {
        r.fail("unknown node type " + std::to_string(type) + " at node '" + n.name + "'");
    }
    const uint32_t childCount = r.u32();
    if (childCount > 1000) r.fail("implausible child count");
    n.children.reserve(childCount);
    for (uint32_t i = 0; i < childCount; ++i) n.children.push_back(readNode(r, depth + 1));
    return n;
}

} // namespace

BohNode parseBoh(const std::vector<uint8_t>& data, const std::string& name) {
    core::ByteReader r(data, name);
    BohNode root = readNode(r, 0);
    if (!r.atEnd()) r.fail("unexpected data after the hierarchy");
    return root;
}

} // namespace assets

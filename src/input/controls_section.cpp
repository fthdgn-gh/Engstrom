#include "input/controls_section.h"

#include "core/byte_reader.h"

#include <cstring>

namespace input {

// The section, little-endian; a text is its length (32 bits) and its bytes
// (UTF-8):
//   version (1); the preset (text); CUSTOM kept (0 / 1);
//   the maps' count, then per map: its name, its bindings' count, each
//   binding (the action, analogue (byte), the control and the second one
//   by name, sign (32 bits), dead zone, saturation (floats), one-shot
//   (byte), attack, decay (floats)), then the actions it leaves unbound
//   (count, names);
//   from version 2: HOLD BRAKE TO REVERSE (byte: 0 no, 1 yes, 2 the
//   preset's).
namespace {

class Writer {
public:
    void u8(uint8_t v) { out.push_back(v); }
    void u32(uint32_t v) {
        for (int k = 0; k < 4; ++k) out.push_back(uint8_t(v >> (8 * k)));
    }
    void f32(float v) {
        uint32_t bits = 0;
        std::memcpy(&bits, &v, 4);
        u32(bits);
    }
    void text(const std::string& s) {
        u32(uint32_t(s.size()));
        out.insert(out.end(), s.begin(), s.end());
    }
    std::vector<uint8_t> out;
};

std::string readText(core::ByteReader& r) {
    const uint32_t size = r.u32();
    if (size > r.remaining()) r.fail("a text longer than the section");
    const std::vector<uint8_t> bytes = r.bytes(size);
    return {bytes.begin(), bytes.end()};
}

} // namespace

std::vector<uint8_t> writeControlsSection(const ControlsChoice& choice) {
    Writer w;
    w.u32(kControlsSectionVersion);
    w.text(choice.preset);
    w.u8(choice.hasCustom ? 1 : 0);
    w.u32(uint32_t(choice.custom.size()));
    for (const ActionMap& m : choice.custom) {
        w.text(m.name);
        w.u32(uint32_t(m.bindings.size()));
        for (const Binding& b : m.bindings) {
            w.text(b.action);
            w.u8(b.analogue ? 1 : 0);
            w.text(controlName(b.control));
            w.text(controlName(b.control2));
            w.u32(uint32_t(b.sign));
            w.f32(b.deadzone);
            w.f32(b.saturation);
            w.u8(b.oneShot ? 1 : 0);
            w.f32(b.attack);
            w.f32(b.decay);
        }
        w.u32(uint32_t(m.cleared.size()));
        for (const std::string& action : m.cleared) w.text(action);
    }
    w.u8(choice.brakeReverses ? (*choice.brakeReverses ? 1 : 0) : 2);
    return w.out;
}

std::optional<ControlsChoice> parseControlsSection(const std::vector<uint8_t>& data) {
    try {
        core::ByteReader r(data, "engstrom.dat Controls");
        const uint32_t version = r.u32();
        if (version < 1 || version > kControlsSectionVersion) return std::nullopt;
        ControlsChoice c;
        c.preset = readText(r);
        c.hasCustom = r.u8() != 0;
        const uint32_t maps = r.u32();
        for (uint32_t i = 0; i < maps; ++i) {
            ActionMap m;
            m.name = readText(r);
            const uint32_t bindings = r.u32();
            for (uint32_t k = 0; k < bindings; ++k) {
                Binding b;
                b.action = readText(r);
                b.analogue = r.u8() != 0;
                const std::string control = readText(r), control2 = readText(r);
                b.control = control.empty() ? Control{} : parseControl(control);
                b.control2 = control2.empty() ? Control{} : parseControl(control2);
                b.sign = r.i32();
                b.deadzone = r.f32();
                b.saturation = r.f32();
                b.oneShot = r.u8() != 0;
                b.attack = r.f32();
                b.decay = r.f32();
                // A control this build does not know (a later one's) is
                // left out, as the controls files' are.
                if (b.control.valid()) m.bindings.push_back(b);
            }
            const uint32_t cleared = r.u32();
            for (uint32_t k = 0; k < cleared; ++k) m.cleared.push_back(readText(r));
            c.custom.push_back(std::move(m));
        }
        if (version >= 2) {
            const uint8_t reverses = r.u8();
            if (reverses < 2) c.brakeReverses = reverses == 1;
        }
        return c;
    } catch (const core::ParseError&) {
        return std::nullopt;
    }
}

} // namespace input

#include "play/lan_car.h"

#include "game/career/career_cars.h"
#include "game/career/career_race.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace play {

namespace {

constexpr int kBlockSlots = 10;

uint8_t slotByte(int8_t slot) {
    return slot < 0 ? 0xff : uint8_t(slot);
}

int8_t slotOf(uint8_t byte) {
    return byte == 0xff || byte > 0x7f ? int8_t(-1) : int8_t(byte);
}

uint32_t argb(const float c[3], uint8_t alpha = 0xff) {
    const auto byte = [](float v) { return uint32_t(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
    return uint32_t(alpha) << 24 | byte(c[0]) << 16 | byte(c[1]) << 8 | byte(c[2]);
}

} // namespace

net::lan::CarBlock carBlockOf(const game::career::CarRecord& car) {
    net::lan::CarBlock b;
    b.carId = car.id().substr(0, 23);
    for (int i = 0; i < kBlockSlots; ++i) {
        b.visual[size_t(i)] = slotByte(car.visual[size_t(i)]);
        b.performance[size_t(i)] = slotByte(car.parts[size_t(i)]);
    }
    b.neon = car.neonColour;
    b.paintBase = car.base;
    b.paintMetallic = car.metallic;
    b.paintPearl = car.pearl;
    b.decal = car.decalColour;
    b.stickers = car.stickerColour;
    b.stickersOn = car.stickers;
    b.metallicShine = car.metallicShine;
    b.pearlShine = car.pearlShine;
    b.dial1 = car.dialPanel;
    b.dial2 = car.dialText;
    b.rim = car.rimColour;
    b.rimChosen = car.rimColoured;
    b.tint = float(car.tintPercent) / 100.0f;
    b.rideHeight = car.rideHeight;
    b.gears = car.gearSlider;
    b.chip = car.chip;
    b.horn = car.horn;
    return b;
}

game::career::CarRecord carRecordOf(const net::lan::CarBlock& b) {
    game::career::CarRecord car;
    const std::string name = b.carId + "_STOCK";
    std::memcpy(car.name.data(), name.data(), std::min(name.size(), car.name.size() - 1));
    for (int i = 0; i < kBlockSlots; ++i) {
        car.visual[size_t(i)] = slotOf(b.visual[size_t(i)]);
        car.parts[size_t(i)] = slotOf(b.performance[size_t(i)]);
    }
    car.neonColour = b.neon;
    car.base = b.paintBase;
    car.metallic = b.paintMetallic;
    car.pearl = b.paintPearl;
    car.decalColour = b.decal;
    car.stickerColour = b.stickers;
    car.stickers = b.stickersOn;
    car.metallicShine = b.metallicShine;
    car.pearlShine = b.pearlShine;
    car.dialPanel = b.dial1;
    car.dialText = b.dial2;
    car.rimColour = b.rim;
    car.rimColoured = b.rimChosen;
    car.tintPercent = int16_t(std::lround(std::clamp(b.tint, 0.0f, 1.0f) * 100.0f));
    car.rideHeight = b.rideHeight;
    car.gearSlider = std::clamp(b.gears, 0.0f, 1.0f);
    car.chip = std::clamp(b.chip, 0.95f, 1.05f);
    car.horn = b.horn;
    return car;
}

game::career::CarRecord carRecordOf(const game::RaceEntry& entry, const assets::CarLook& look) {
    game::career::CarRecord car;
    const std::string name = entry.car + "_STOCK";
    std::memcpy(car.name.data(), name.data(), std::min(name.size(), car.name.size() - 1));
    for (int i = 0; i < assets::kVisualSlots; ++i) car.visual[size_t(i)] = int8_t(look.slots[size_t(i)]);
    car.visual[9] = look.neon ? 0 : -1;
    for (size_t i = 0; i < car.parts.size() && i < entry.parts.slot.size(); ++i)
        car.parts[i] = int8_t(entry.parts.slot[i]);
    car.base = argb(look.paint.base);
    car.metallic = argb(look.paint.metallic);
    car.pearl = argb(look.paint.pearlescent);
    car.metallicShine = look.paint.metallicShine;
    car.pearlShine = look.paint.pearlescentShine;
    car.neonColour = argb(look.neonColour);
    car.decalColour = argb(look.decalColour);
    if (look.dials) {
        car.dialPanel = argb(look.dialPanel, uint8_t(car.dialPanel >> 24));
        car.dialText = argb(look.dialText, uint8_t(car.dialText >> 24));
    }
    car.rimColoured = look.rimColoured ? 1 : 0;
    car.rimColour = argb(look.rimColour);
    car.stickers =
        std::any_of(look.stickers.begin(), look.stickers.end(), [](const std::string& s) { return !s.empty(); });
    car.stickerColour = argb(look.stickerColour);
    car.tintPercent = int16_t(std::lround(std::clamp(look.tint, 0.0f, 1.0f) * 100.0f));
    car.rideHeight = look.rideHeight;
    car.gearSlider = entry.parts.gearSlider;
    car.chip = entry.parts.chip;
    car.horn = uint32_t(entry.parts.horn);
    return car;
}

LanCar lanCar(const net::lan::CarBlock& block, const std::string& name, const assets::PartCatalogue& catalogue) {
    const game::career::CarRecord record = carRecordOf(block);
    LanCar car;
    car.entry.car = record.id();
    car.entry.parts = game::career::recordParts(record, false);
    car.entry.driverName = name;
    car.look = game::career::recordLook(record, catalogue);
    return car;
}

} // namespace play

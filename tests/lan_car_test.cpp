// A car record into the LAN car block and back: every field the block
// carries survives; what it does not (wear, money) is the record's default.

#include "play/lan_car.h"

#include <cstdio>

namespace {
int failures = 0;
void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}
} // namespace

int main() {
    game::career::CarRecord r;
    const char name[] = "MAZDA_RX8_STOCK";
    for (size_t i = 0; i < sizeof(name); ++i) r.name[i] = name[i];
    r.visual = {0, 2, -1, 1, -1, -1, -1, -1, 3, 1};
    r.parts = {1, -1, 2, -1, -1, 0, -1, -1, -1, 4};
    r.base = 0xff102030;
    r.metallic = 0xff405060;
    r.pearl = 0xff708090;
    r.metallicShine = 0.7f;
    r.pearlShine = 0.3f;
    r.neonColour = 0xff00ff00;
    r.dialPanel = 0xc8112233;
    r.dialText = 0xc8445566;
    r.rimColour = 0xffabcdef;
    r.rimColoured = 1;
    r.tintPercent = 50;
    r.rideHeight = 0.25f;
    r.gearSlider = 0.75f;
    r.chip = 1.05f;
    r.horn = 4;
    r.tyreWear = 0.5f;

    const net::lan::CarBlock b = play::carBlockOf(r);
    check(b.carId == "MAZDA_RX8" && b.visual[0] == 0 && b.visual[2] == 0xff && b.performance[9] == 4 &&
              b.performance[1] == 0xff,
          "block: the id without _STOCK, slots with 0xff for none");
    const game::career::CarRecord back = play::carRecordOf(b);
    check(back.id() == "MAZDA_RX8" && back.visual == r.visual && back.parts == r.parts && back.base == r.base &&
              back.metallic == r.metallic && back.pearl == r.pearl && back.metallicShine == r.metallicShine &&
              back.neonColour == r.neonColour && back.dialPanel == r.dialPanel && back.dialText == r.dialText &&
              back.rimColour == r.rimColour && back.rimColoured == 1 && back.tintPercent == 50 &&
              back.rideHeight == r.rideHeight && back.gearSlider == r.gearSlider && back.chip == r.chip &&
              back.horn == 4,
          "record: every field the block carries comes back");
    check(back.tyreWear == 0.0f, "record: the wear is not sent (a new car)");

    std::printf("%s (%d failure(s))\n", failures ? "FAILED" : "passed", failures);
    return failures ? 1 : 0;
}

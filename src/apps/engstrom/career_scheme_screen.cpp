#include "career_scheme_screen.h"

#include "career_text.h"
#include "game/career/career_cars.h"

#include <cmath>
#include <cstring>

namespace engstrom {

namespace {

using PC = assets::PartCategory;

// The scheme's values, in the profile's order.
enum Field {
    Base,
    Metallic,
    Pearl,
    MetallicShine,
    PearlShine,
    DialPanel,
    DialText,
    Tint,
    Stickers,
    StickerColour,
    Decal,
    DecalColour,
    RimColour,
    RimColoured,
    Rim,
    Neon,
    NeonColour
};

uint32_t bitsOf(float f) {
    uint32_t u = 0;
    std::memcpy(&u, &f, sizeof u);
    return u;
}

float floatOf(uint32_t u) {
    float f = 0;
    std::memcpy(&f, &u, sizeof f);
    return f;
}

} // namespace

std::string CareerSchemeScreen::line(int n) const {
    return n >= 0 && size_t(n) < strings_.size() ? strings_[size_t(n)] : std::string();
}

game::career::CarRecord& CareerSchemeScreen::car() {
    return career_->state().garage[size_t(car_)];
}

CareerSchemeScreen::Scheme CareerSchemeScreen::fromBytes(const std::vector<uint8_t>& b) {
    Scheme s{};
    for (size_t i = 0; i < s.size() && i * 4 + 3 < b.size(); ++i)
        s[i] = uint32_t(b[i * 4]) | uint32_t(b[i * 4 + 1]) << 8 | uint32_t(b[i * 4 + 2]) << 16 |
               uint32_t(b[i * 4 + 3]) << 24;
    return s;
}

std::vector<uint8_t> CareerSchemeScreen::toBytes(const Scheme& s) {
    std::vector<uint8_t> b;
    for (uint32_t v : s) {
        for (int k = 0; k < 4; ++k) b.push_back(uint8_t(v >> (8 * k)));
    }
    return b;
}

void CareerSchemeScreen::use(game::career::Career& career, int car, GaragePreview* preview, const Scheme& crew) {
    career_ = &career;
    car_ = car;
    preview_ = preview;
    crew_ = crew;
}

CareerSchemeScreen::Scheme CareerSchemeScreen::lookOf(const game::career::CarRecord& r) const {
    Scheme s{};
    s[Base] = r.base, s[Metallic] = r.metallic, s[Pearl] = r.pearl;
    s[MetallicShine] = bitsOf(r.metallicShine), s[PearlShine] = bitsOf(r.pearlShine);
    s[DialPanel] = r.dialPanel, s[DialText] = r.dialText;
    s[Tint] = bitsOf(float(r.tintPercent) / 100.0f);
    s[Stickers] = r.stickers, s[StickerColour] = r.stickerColour;
    s[Decal] = uint32_t(int32_t(r.visual[8])), s[DecalColour] = r.decalColour;
    s[RimColour] = r.rimColour, s[RimColoured] = r.rimColoured;
    s[Rim] = uint32_t(int32_t(r.parts[size_t(PC::Wheel)]));
    s[Neon] = uint32_t(int32_t(r.visual[9])), s[NeonColour] = r.neonColour;
    return s;
}

void CareerSchemeScreen::put(const Scheme& s, bool asCrew) {
    game::career::CarRecord& r = car();
    r.base = s[Base], r.metallic = s[Metallic], r.pearl = s[Pearl];
    r.metallicShine = floatOf(s[MetallicShine]), r.pearlShine = floatOf(s[PearlShine]);
    r.dialPanel = s[DialPanel], r.dialText = s[DialText];
    r.tintPercent = int16_t(std::lround(floatOf(s[Tint]) * 100.0f));
    r.stickers = s[Stickers], r.stickerColour = s[StickerColour];
    // The crew's PROTO decal only on a prototype (the car keeps its own).
    const int decal = int(int32_t(s[Decal]));
    if (!asCrew || decal != 0 || game::career::prototypeParts(r.parts, career_->data()) >= 4)
        r.visual[8] = int8_t(decal);
    r.decalColour = s[DecalColour];
    r.rimColour = s[RimColour], r.rimColoured = s[RimColoured];
    r.parts[size_t(PC::Wheel)] = int8_t(int32_t(s[Rim]));
    r.visual[9] = int8_t(int32_t(s[Neon])), r.neonColour = s[NeonColour];
    if (preview_) preview_->changed();
}

void CareerSchemeScreen::open(play::FrontEndWindow& w) {
    (void)w;
    if (!career_) return;
    own_ = lookOf(car());
    previewing_ = false;
}

int CareerSchemeScreen::cost() const {
    // What differs from the car's own look: base $1,000, metallic $3,000
    // (a scheme metallic with every channel lit), pearlescent $5,000 (one
    // apart from the scheme's base), rim colour $500, tint $299, a rim its
    // price, a decal $2,000. Dials, stickers, colours, neon, shine: free.
    int c = 0;
    const auto rgbLit = [](uint32_t v) { return (v & 0xff) && (v >> 8 & 0xff) && (v >> 16 & 0xff); };
    if (own_[Base] != crew_[Base]) c += 1000;
    if (own_[Metallic] != crew_[Metallic] && rgbLit(crew_[Metallic])) c += 3000;
    if (own_[Pearl] != crew_[Pearl] && crew_[Pearl] != crew_[Base]) c += 5000;
    if (own_[RimColour] != crew_[RimColour]) c += 500;
    if (floatOf(own_[Tint]) != floatOf(crew_[Tint])) c += 299;
    const int rim = int(int32_t(crew_[Rim]));
    if (rim != int(int32_t(own_[Rim])) && rim > -1) {
        const auto& wheels = career_->data().parts->catalogue.of(PC::Wheel);
        if (!wheels.empty()) c += wheels[size_t(rim) < wheels.size() ? size_t(rim) : 0].cost;
    }
    if (own_[Decal] != crew_[Decal]) c += 2000;
    return c;
}

CareerSchemeScreen::Choice CareerSchemeScreen::step(play::FrontEndWindow& w, frontend::UiCode code,
                                                    frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    if (!career_) return Choice::Back;
    const frontend::Menu* menu = w.menus().find("MENU");
    const frontend::MenuItem* item = menu ? menu->selectedItem() : nullptr;
    const bool apply = item && item->action == "apply";
    // APPLY highlighted: the crew's look on the car; SAVE: the car's own.
    if (apply && !previewing_) {
        previewing_ = true;
        put(crew_, true);
    } else if (!apply && previewing_) {
        previewing_ = false;
        put(own_, false);
    }
    if (code == C::Back) {
        put(own_, false);
        sounds.play("CLICK");
        return Choice::Back;
    }
    if (code != C::Select || !item) return Choice::None;
    // The scheme's tint and shines taken as the car's when within 0.05.
    for (int f : {int(Tint), int(MetallicShine), int(PearlShine)}) {
        if (std::fabs(floatOf(crew_[size_t(f)]) - floatOf(own_[size_t(f)])) < 0.05f) crew_[size_t(f)] = own_[size_t(f)];
    }
    if (!apply) {
        if (crew_ == own_) {
            text_ = line(1919);  // THIS SCHEME IS ALREADY SAVED
            return Choice::Box;
        }
        saving_ = true;
        text_ = line(1916) + "\n" + line(86);
        return Choice::Ask;
    }
    // Applied already: every value equal (a crew PROTO decal matches any).
    bool same = true;
    for (size_t i = 0; i < crew_.size(); ++i) {
        if (i == size_t(Decal) && crew_[i] == 0) continue;
        same = same && crew_[i] == own_[i];
    }
    if (same) {
        text_ = line(1920);  // THIS SCHEME IS ALREADY APPLIED
        return Choice::Box;
    }
    saving_ = false;
    cost_ = career_->price(cost());
    if (career_->state().player.money > cost_) {
        text_ = line(1917) + "\n" + "\n " + careerMoney(cost_) + " \n" + "\n" + line(86);
        return Choice::Ask;
    }
    sounds.play("NO");
    text_ = "\n " + careerMoney(cost_) + " \n" + "\n" + line(1884);
    return Choice::Refused;
}

bool CareerSchemeScreen::answer(bool yes) {
    if (!yes || !career_) return false;
    if (saving_) {
        crew_ = own_;
        return true;
    }
    // Paid (it stops at 0); the car keeps the crew's look.
    career_->addMoney(-cost_);
    career_->garageChanged();
    return false;
}

} // namespace engstrom

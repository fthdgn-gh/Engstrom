#pragma once

// A car's damage (docs/formats/damage.md): hard knocks dent its body on a
// grid of cells by angle round the car; the cells the bumpers and the
// bonnet cover pass their dents on to those parts. Past fixed amounts of
// front bumper (F), rear bumper (R) and bonnet (B) damage things fail, once
// each: the lights break, the nitro tank leaks, the turbo blows, the
// steering pulls to one side.
//
// Units: centimetres, the car's body frame (x right, y up, z forward).

#include "core/math.h"

#include <array>
#include <cstdint>
#include <vector>

namespace game {

// The car model's meshes the damage covers, as the model sets up its nodes:
// each mesh's vertices plus its node's translation (no rotation), every LOD
// group.
struct DamageShape {
    enum Part { Other = -1, FrontBumper, RearBumper, Bonnet, SkirtLeft, SkirtRight };
    struct Mesh {
        int part = Other;  // the chassis and sponsor decal: cells only
        std::vector<core::Vec3> points;
    };
    std::vector<Mesh> meshes;
    // Each part's node (FBUMP, RBUMP, BONNET, SSKIRT_L, SSKIRT_R): whether
    // the model has it, and its origin in the car's space (cm): where a
    // loose part turns about (game::PartWobble).
    std::array<bool, 5> partNode{};
    std::array<core::Vec3, 5> partOrigin{};
    // Which parts the model has (its FBUMP, RBUMP, BONNET nodes): a missing
    // one's tests are skipped (docs: "What fails").
    bool front = false, rear = false, bonnet = false;
};

// The cell (0..255) a point (body frame, cm) bins to, whether a cell exists
// there or not: the car model bins its vertices the same way to draw the
// dents.
int dentCell(core::Vec3 point);

// A dent a cell took (to draw: the model's vertices in that cell are pushed
// along `direction`, docs/formats/damage.md "Dents").
struct Dent {
    int cell = 0;
    core::Vec3 direction;  // the hit's normal, body frame
    float amount = 0;      // what the cell took (after its cap)
    float total = 0;       // its dent now
};

// The dents: 16 x 16 cells by yaw and roll angle round the car's origin
// (docs/formats/damage.md, "The deformer"). Only cells the model's vertices
// fall in exist; each counts the parts' vertices in it.
class DentGrid {
public:
    static constexpr int kParts = 5;  // front and rear bumpers, bonnet, left and right skirts

    void build(const DamageShape& shape);
    // The cell a point (body frame, cm) falls in, -1 where there is none.
    int cellAt(core::Vec3 point) const;
    // The existing cells round one (wrapping round the car, not over the top).
    const std::vector<int>& around(int cell) const { return around_[size_t(cell)]; }
    // Dents a cell by `amount`, up to its cap; the parts it covers gain its
    // new total, each in proportion to its vertices there. What it took goes
    // to `log`. `hits` gains the whole amount the same way, cap or not (a
    // full cell too): how loose the parts hang.
    void dent(int cell, core::Vec3 direction, float amount, std::array<float, kParts>& parts,
              std::array<float, kParts>& hits, std::vector<Dent>& log);

    void clear();
    // A cell's dent this race (0 where there is no cell).
    float cellDent(int cell) const { return cells_[size_t(cell)].dent; }
    // Its damage from earlier races (docs/formats/damage.md, "Between
    // races"): it counts towards the cap. A cell given some exists, model
    // vertices in it or not; link() then joins it to the cells round it.
    float oldDent(int cell) const { return cells_[size_t(cell)].old; }
    void setOldDent(int cell, float old);
    void link();
    // This race's dents forgotten (kept in `old` by the caller, if wanted).
    void clearRecent();

    static constexpr int kCells = 16 * 16;

private:
    static constexpr int kSide = 16;
    struct Cell {
        bool exists = false;
        std::array<int, kParts> partVertices{};  // the parts' vertices in it
        float dent = 0;                          // this race's
        float old = 0;                           // earlier races' (a replayed save)
    };

    std::array<Cell, size_t(kSide* kSide)> cells_;
    std::array<std::vector<int>, size_t(kSide* kSide)> around_;
    std::array<int, kParts> partTotals_{};  // each part's vertices in all
};

class CarDamage {
public:
    using Part = DamageShape::Part;

    // The model's meshes: the cells and each part's vertex count.
    void setShape(const DamageShape& shape);

    // A knock this step, as game::CarEffects measures it (2 x the change of
    // velocity in cm/s, x4 against a car; 0: none), and where: a contact's
    // point from the centre of gravity and the other surface's normal, both
    // in the body frame. `ai`: an AI car takes 1.5 x the damage. `other`:
    // the car hit, if any: it takes the same hits at (-point, -normal).
    // The caller skips finished cars and the race's first 0.25 s.
    struct Knock {
        float impulse = 0;
        bool upsideDown = false;
        core::Vec3 point, normal;  // cm, unit
    };
    // Returns the knock's damage amount, 0 when it did not dent (below the
    // threshold); a dent is a PerfectLap's crash.
    float knock(const Knock& k, bool ai, CarDamage* other);
    // Which of a knock's `count` contacts it takes.
    size_t pickContact(size_t count) { return size_t(random_.next()) % count; }

    // Once a step, after the controls are chosen: the failures past their
    // thresholds; `steering` gets the pull. `nitroLeft` is the tank (it
    // leaks: the local player's only); `turbo` (the turbo's boost factor,
    // 1 = none) is set to 1 when it blows. `player`: the local human.
    void update(float& steering, float& nitroLeft, float& turbo, bool hasTurbo, bool hasNitro, bool player);

    // Each cell's dent this race, in the grid's order (the career keeps it
    // with the car: docs/formats/damage.md, "Between races").
    std::array<float, DentGrid::kCells> cellDents() const {
        std::array<float, DentGrid::kCells> out{};
        for (int c = 0; c < DentGrid::kCells; ++c) out[size_t(c)] = grid_.cellDent(c);
        return out;
    }

    // The dents taken since the last call (the car model draws them).
    std::vector<Dent> takeDents() { return std::move(dents_); }

    // A saved car's damage put on its fresh model, as the game does when it
    // sets a car up (docs/formats/damage.md, "Between races"): each damaged
    // cell (0..20, the grid's order), in order, is hit with half its damage
    // along a random direction, a quarter going to each cell round it; then
    // this race's part is forgotten and the parts' looseness is x 0.2. The
    // dents to draw come out of takeDents().
    void replaySaved(const std::array<float, DentGrid::kCells>& cells);

    // How loose a part hangs (game::PartWobble): every hit on it so far,
    // capped cells too, x 0.05.
    float looseness(Part p) const { return hits_[size_t(p)] * kPartScale; }
    bool hasPartNode(Part p) const { return partNode_[size_t(p)]; }
    core::Vec3 partNode(Part p) const { return partOrigin_[size_t(p)]; }

    // A part's damage: 1 about crushed (not capped).
    float part(Part p) const { return parts_[size_t(p)] * kPartScale; }

    // The failures (latched until a repair).
    bool headlightsBroken() const { return headlights_; }
    bool brakeLightsBroken() const { return brakeLights_; }
    bool reversingLightBroken() const { return reversing_; }
    bool steeringDamaged() const { return steering_; }
    bool pullsRight() const { return pullRight_; }
    bool turboBlown() const { return turbo_; }
    bool nitroLeaking() const { return leak_; }
    // The neon (when the car has one): damaged past 0.5 front damage (it
    // flickers), gone past 0.99 after that.
    bool neonDamaged() const { return neonDamaged_; }
    bool neonGone() const { return neonGone_; }
    // The reversing light breaks past this rear damage: 0.1 for some car
    // types, else 0.5 (set when the car is made).
    void setReversingThreshold(float r) { reversingAt_ = r; }

private:
    static constexpr float kPartScale = 0.05f;

    // The C runtime's rand() sequence (15-bit, seed 1), which the damage's
    // random picks follow.
    struct Rand15 {
        uint32_t state = 1;
        int next() {
            state = state * 214013u + 2531011u;
            return int((state >> 16) & 0x7fff);
        }
    };
    // One hit: its cell and the cells round it.
    void hit(core::Vec3 point, core::Vec3 direction, float amount);

    DentGrid grid_;
    std::array<float, DentGrid::kParts> parts_{}, hits_{};
    std::array<bool, DentGrid::kParts> partNode_{};
    std::array<core::Vec3, DentGrid::kParts> partOrigin_{};
    bool hasFront_ = false, hasRear_ = false, hasBonnet_ = false;
    bool headlights_ = false, brakeLights_ = false, reversing_ = false;
    bool steering_ = false, pullRight_ = false, turbo_ = false, leak_ = false;
    bool neonDamaged_ = false, neonGone_ = false;
    float reversingAt_ = 0.5f;
    Rand15 random_;
    std::vector<Dent> dents_;
};

} // namespace game

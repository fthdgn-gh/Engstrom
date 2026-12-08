// Tests for game::LampGrid on hand-made lamp sets: no grid below two lamps,
// the cell size from the closest pair (floored at 20 m), the two nearest
// lamps per cell, ties kept by the earlier lamp, and the lookup's clamping.

#include "game/race/lamp_grid.h"

#include <cstdio>
#include <utility>

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

bool is(std::pair<int, int> got, int a, int b) {
    return got.first == a && got.second == b;
}

} // namespace

int main() {
    check(game::LampGrid({}).empty(), "no lamps: no grid");
    check(game::LampGrid({{0, 0, 0}}).empty(), "one lamp: no grid");
    check(is(game::LampGrid({{0, 0, 0}}).lampsAt({0, 0, 0}), -1, -1), "no grid: no lamps");

    // Three lamps 40 m apart along x (z spread 20 m): cells of 20 m
    // (1/(0.5 x 4000) per cm: 8000 cm -> 4 columns, 2000 cm -> 1 row).
    const game::LampGrid row({{0, 500, 0}, {4000, 500, 0}, {8000, 500, 2000}});
    check(row.columns() == 4 && row.rows() == 1, "cell size from the closest pair");
    check(is(row.lampsAt({100, 0, 100}), 0, 1), "first cell: lamp 0, then lamp 1");
    check(is(row.lampsAt({7900, 0, 100}), 2, 1), "last cell: lamp 2, then lamp 1");
    check(is(row.lampsAt({-5000, 0, -5000}), 0, 1), "outside: clamped to the first cell");
    check(is(row.lampsAt({99999, 0, 0}), 2, 1), "outside: clamped to the last cell");

    // Close lamps: the spacing is floored at 20 m (5 m apart -> 2 m cells
    // would be too fine): 1000 cm span -> 1 column.
    const game::LampGrid close({{0, 0, 0}, {500, 0, 0}, {1000, 0, 0}});
    check(close.columns() == 1, "spacing floored at 20 m");
    // One cell, centre x 500: lamp 1 nearest; lamps 0 and 2 tie, lamp 0 kept.
    check(is(close.lampsAt({500, 0, 0}), 1, 0), "ties: the earlier lamp stays");

    // Lamps far apart: a cell that only lamp 0 reaches keeps it twice.
    const game::LampGrid far({{0, 0, 0}, {20000, 0, 0}, {20000, 0, 2000}});
    check(is(far.lampsAt({0, 0, 0}), 0, 0), "reached only by lamp 0: (0, 0)");

    std::printf("%s\n", failures ? "FAILED" : "all passed");
    return failures ? 1 : 0;
}

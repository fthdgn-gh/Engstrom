#pragma once

// A ColourChart element's logic (docs/formats/ui-windows.md, "ColourChart"):
// a grid of 23 rows by 49 columns (six hue blocks of seven, then a grey
// one), a cursor moved by the held directions, the colour under it. What
// the chart shows is the `ui_colourbar` box under it; the colours here are
// the game's own formula, which that picture only approximates.

#include "frontend/ui_input.h"

#include <cstdint>

namespace frontend {

class ColourChart {
public:
    static constexpr int kRows = 23, kColumns = 49;

    // A cell's colour, 0xAARRGGBB (opaque).
    static uint32_t cell(int column, int row);

    // The cursor on the first cell (row by row) within 7 of `colour` in
    // each channel, `colour` being a colour this chart gave (it is taken
    // back by 4/3 first); stays put when none matches.
    void find(uint32_t colour);
    // Time passes: a held direction moves the cursor a cell, then waits
    // 0.03 s; the pulse runs (0 to 1 in 0.5 s, again).
    void step(const UiKeys& held, float seconds);
    // The cursor to the cell at `across`, `down` (0..1 over the chart: a
    // finger's place on it).
    void pointAt(float across, float down);
    // The colour chosen: the cell's x 0.75 per channel.
    uint32_t colour() const;

    int column() const { return column_; }
    int row() const { return row_; }
    float pulse() const { return pulse_; }

private:
    int column_ = 0, row_ = 0;
    float wait_ = 0, pulse_ = 0;
};

} // namespace frontend

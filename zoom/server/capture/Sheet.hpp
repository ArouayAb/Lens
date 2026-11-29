#pragma once

#include <cstdint>
#include <vector>
#include "zoom/server/capture/Image.hpp"

namespace Zoom {

    // A contact sheet: several pictures of the same size in one, in rows, each with its frame number drawn at its top left corner (a small digit font of the server's own: the engine's overlay font is not reachable from here).
    // Pure functions of their input, so that the same pictures give the same bytes.
    struct SheetCell {
        Image picture;
        uint64_t frame{0};
    };

    struct SheetLayout {
        uint32_t columns{1};
        uint32_t rows{1};
        uint32_t width{0};   // the size of the whole sheet
        uint32_t height{0};
    };

    // The most a sheet may be on a side, in pixels.
    inline constexpr uint32_t largestSheetSide = 4096;
    // The space between the cells, and around them.
    inline constexpr uint32_t sheetGap = 2;

    // How `count` pictures of `cellWidth` by `cellHeight` are laid out in `columns` columns (0: a shape as close to a square as there is room for). Throws std::invalid_argument saying why when the sheet would be more than
    // largestSheetSide on a side, or there is nothing to lay out.
    [[nodiscard]] SheetLayout layoutSheet(size_t count, uint32_t cellWidth, uint32_t cellHeight, uint32_t columns);

    // The sheet: the cells in order, left to right and top to bottom, with `label` (the frame number of each) drawn on them or not. All the pictures must have the size of the first; throws std::invalid_argument otherwise.
    [[nodiscard]] Image composeSheet(const std::vector<SheetCell>& cells, uint32_t columns, bool label);

    // Draws `value` in white digits on a black bar with the corner at (x, y), each dot of the font `dot` pixels (cut where the picture ends). Returns the width of the bar.
    uint32_t drawNumber(Image& image, uint32_t x, uint32_t y, uint64_t value, uint32_t dot);

} // Zoom

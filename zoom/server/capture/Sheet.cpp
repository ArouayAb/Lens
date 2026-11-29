#include "zoom/server/capture/Sheet.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <string>

namespace Zoom {

    namespace {

        // The ten digits, each 3 dots wide and 5 high, a row to a number (the three low bits, left dot highest).
        constexpr std::array<std::array<uint8_t, 5>, 10> digitFont{{
            {{0b111, 0b101, 0b101, 0b101, 0b111}}, {{0b010, 0b110, 0b010, 0b010, 0b111}}, {{0b111, 0b001, 0b111, 0b100, 0b111}}, {{0b111, 0b001, 0b111, 0b001, 0b111}}, {{0b101, 0b101, 0b111, 0b001, 0b001}},
            {{0b111, 0b100, 0b111, 0b001, 0b111}}, {{0b111, 0b100, 0b111, 0b101, 0b111}}, {{0b111, 0b001, 0b001, 0b001, 0b001}}, {{0b111, 0b101, 0b111, 0b101, 0b111}}, {{0b111, 0b101, 0b111, 0b001, 0b111}}}};
        constexpr uint32_t glyphWidth = 3;
        constexpr uint32_t glyphHeight = 5;
        constexpr uint32_t glyphSpacing = 1;  // dots between two digits
        constexpr uint32_t barPadding = 1;    // dots around the digits, inside the bar
        constexpr uint32_t labelMargin = 2;   // pixels between the corner of a cell and its bar
        constexpr uint32_t cellHeightPerDot = 60; // a dot is a pixel for every this many pixels of the cell's height, at least one
        constexpr uint8_t background = 24;    // the grey between the cells
        constexpr uint8_t channelCount = 4;

        void paint(Image& image, uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint8_t grey)
        {
            for (uint32_t row = y; row < std::min(y + height, image.height); ++row) {
                for (uint32_t column = x; column < std::min(x + width, image.width); ++column) {
                    uint8_t* pixel = image.rgba.data() + (static_cast<size_t>(row) * image.width + column) * channelCount;
                    pixel[0] = pixel[1] = pixel[2] = grey;
                    pixel[3] = 255;
                }
            }
        }

    } // namespace

    SheetLayout layoutSheet(size_t count, uint32_t cellWidth, uint32_t cellHeight, uint32_t columns)
    {
        if (count == 0 || cellWidth == 0 || cellHeight == 0) throw std::invalid_argument("a sheet needs at least one picture of some size");
        SheetLayout layout;
        layout.columns = columns != 0 ? columns : static_cast<uint32_t>(std::ceil(std::sqrt(static_cast<double>(count))));
        layout.columns = static_cast<uint32_t>(std::min<size_t>(layout.columns, count));
        layout.rows = static_cast<uint32_t>((count + layout.columns - 1) / layout.columns);
        const uint64_t width = static_cast<uint64_t>(layout.columns) * (cellWidth + sheetGap) + sheetGap;
        const uint64_t height = static_cast<uint64_t>(layout.rows) * (cellHeight + sheetGap) + sheetGap;
        if (width > largestSheetSide || height > largestSheetSide) {
            throw std::invalid_argument("the sheet would be " + std::to_string(width) + " by " + std::to_string(height) + " pixels, more than " + std::to_string(largestSheetSide) + " on a side: ask for a smaller scale, fewer frames or more columns");
        }
        layout.width = static_cast<uint32_t>(width);
        layout.height = static_cast<uint32_t>(height);
        return layout;
    }

    uint32_t drawNumber(Image& image, uint32_t x, uint32_t y, uint64_t value, uint32_t dot)
    {
        const std::string digits = std::to_string(value);
        const uint32_t barWidth = (static_cast<uint32_t>(digits.size()) * (glyphWidth + glyphSpacing) - glyphSpacing + 2 * barPadding) * dot;
        paint(image, x, y, barWidth, (glyphHeight + 2 * barPadding) * dot, 0);
        uint32_t at = x + barPadding * dot;
        for (const char digit : digits) {
            const auto& glyph = digitFont[static_cast<size_t>(digit - '0')];
            for (uint32_t row = 0; row < glyphHeight; ++row) {
                for (uint32_t column = 0; column < glyphWidth; ++column) {
                    if ((glyph[row] >> (glyphWidth - 1 - column)) & 1u) paint(image, at + column * dot, y + (barPadding + row) * dot, dot, dot, 255);
                }
            }
            at += (glyphWidth + glyphSpacing) * dot;
        }
        return barWidth;
    }

    Image composeSheet(const std::vector<SheetCell>& cells, uint32_t columns, bool label)
    {
        if (cells.empty()) throw std::invalid_argument("a sheet needs at least one picture");
        const uint32_t cellWidth = cells.front().picture.width;
        const uint32_t cellHeight = cells.front().picture.height;
        for (const SheetCell& cell : cells) {
            if (cell.picture.width != cellWidth || cell.picture.height != cellHeight || cell.picture.rgba.size() != static_cast<size_t>(cellWidth) * cellHeight * channelCount) {
                throw std::invalid_argument("the pictures of a sheet must all be the size of the first");
            }
        }
        const SheetLayout layout = layoutSheet(cells.size(), cellWidth, cellHeight, columns);
        Image sheet;
        sheet.width = layout.width;
        sheet.height = layout.height;
        sheet.rgba.assign(static_cast<size_t>(layout.width) * layout.height * channelCount, 0);
        paint(sheet, 0, 0, layout.width, layout.height, background);
        const uint32_t dot = std::max<uint32_t>(1, cellHeight / cellHeightPerDot);
        for (size_t index = 0; index < cells.size(); ++index) {
            const uint32_t x = sheetGap + static_cast<uint32_t>(index % layout.columns) * (cellWidth + sheetGap);
            const uint32_t y = sheetGap + static_cast<uint32_t>(index / layout.columns) * (cellHeight + sheetGap);
            for (uint32_t row = 0; row < cellHeight; ++row) {
                std::copy_n(cells[index].picture.rgba.data() + static_cast<size_t>(row) * cellWidth * channelCount, static_cast<size_t>(cellWidth) * channelCount, sheet.rgba.data() + (static_cast<size_t>(y + row) * layout.width + x) * channelCount);
            }
            if (label) drawNumber(sheet, x + labelMargin, y + labelMargin, cells[index].frame, dot);
        }
        return sheet;
    }

} // Zoom

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace Zoom {

    // The frame thumbnails the analysis works on: for each frame a small grid of the final picture, one pixel of red, green, blue and alpha (8 bits, sRGB) for each cell. Frames are in rising order and may have gaps.
    // Everything here is a pure function of its input, so that the methods and the tests use the same code.
    struct ThumbnailSet {
        uint32_t columns{0};
        uint32_t rows{0};
        std::vector<uint64_t> frames;
        std::vector<uint8_t> pixels; // frames.size() grids, one after the other, row by row from the top left

        [[nodiscard]] size_t cellCount() const noexcept { return static_cast<size_t>(columns) * rows; }
        [[nodiscard]] const uint8_t* grid(size_t index) const noexcept { return pixels.data() + index * cellCount() * 4; }
    };

    // A coarser grid to look at the thumbnails with: each of its cells takes the mean of the cells of the thumbnail under it. It cannot have more cells than the thumbnail.
    struct GridSize {
        uint32_t columns{0};
        uint32_t rows{0};
    };

    // A rectangle of a grid, in its cells.
    struct CellRect {
        uint32_t x{0};
        uint32_t y{0};
        uint32_t width{0};
        uint32_t height{0};
    };

    // The brightness (luma of the encoded values, 0 to 1) of each cell of `grid` in every frame: [frame * cells + cell], cells row by row. Throws std::invalid_argument when the grid is empty or larger than the thumbnail.
    [[nodiscard]] std::vector<float> lumaGrid(const ThumbnailSet& set, GridSize grid);

    // What counts as a jump: a change that is over the threshold and also several times what the cell changes by from frame to frame as a rule (a smooth move of the camera changes every cell a little, all the time; a light that
    // turns on changes a few cells at once, once).
    inline constexpr double jumpOverTypicalChange = 4.0;
    // How many cells, frames and jumps of a cell one answer lists (the rest is counted).
    inline constexpr size_t maxCellsListed = 100;
    inline constexpr size_t maxFramesListed = 200;
    inline constexpr size_t maxJumpsPerCell = 20;

    struct CellChange {
        uint32_t x{0};
        uint32_t y{0};
        double maxChange{0.0};       // the largest change from one frame to the next
        uint64_t frame{0};           // the frame in which it happened (the later of the two)
        double typicalChange{0.0};   // the median of the cell's changes
        size_t jumpCount{0};
        std::vector<uint64_t> jumps; // the frames of the first jumps
    };

    struct FrameChange {
        uint64_t frame{0};
        size_t cells{0};             // how many cells jumped in this frame
        double maxChange{0.0};
    };

    struct TemporalResult {
        GridSize grid;
        size_t framesLooked{0};      // the frames in the range
        size_t changesLooked{0};     // the pairs of following frames that were compared (a gap in the frames is not a pair)
        std::vector<CellChange> cells;   // the cells that jumped, the biggest jump first
        std::vector<FrameChange> frames; // the frames in which a cell jumped, in order
        size_t cellsOver{0};         // how many cells jumped in all (more than listed when the list was cut)
        size_t framesOver{0};
    };

    // Per cell of the grid, the biggest change of brightness from one frame to the next and where the cell jumped over `threshold` (0 to 1, in brightness).
    [[nodiscard]] TemporalResult analyzeTemporal(const ThumbnailSet& set, GridSize grid, double threshold);

    struct RegionDifference {
        uint32_t x{0};
        uint32_t y{0};
        double lumaChange{0.0};      // brightness in b minus brightness in a
        double colorChange{0.0};     // the biggest difference of one channel (0 to 1)
    };

    struct DiffResult {
        GridSize grid;
        double meanLumaChange{0.0};  // the mean of the absolute differences of brightness
        double maxLumaChange{0.0};
        size_t regionsOver{0};       // the regions that differ at all
        std::vector<RegionDifference> regions; // the ones that differ most, first
    };

    // The difference of two thumbnails (each columns * rows cells of four bytes), per cell of the grid, biggest first (at most `limit` regions are listed).
    [[nodiscard]] DiffResult diffGrids(const uint8_t* a, const uint8_t* b, uint32_t columns, uint32_t rows, GridSize grid, size_t limit);

    struct StableResult {
        bool stable{true};
        size_t changesLooked{0};
        double maxChange{0.0};       // the largest change of the region's brightness from one frame to the next
        uint64_t frame{0};           // where it was
    };

    // Whether the mean brightness of `region` (cells of the thumbnail) never changes by more than `maxDelta` from one frame to the next.
    [[nodiscard]] StableResult analyzeStable(const ThumbnailSet& set, const CellRect& region, double maxDelta);

    // The brightness of one encoded pixel (Rec. 709 weights on the 8-bit values, 0 to 1).
    [[nodiscard]] double encodedLuma(const uint8_t* pixel) noexcept;

} // Zoom

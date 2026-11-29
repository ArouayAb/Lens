#include "zoom/server/analyze/Thumbnails.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <stdexcept>

namespace Zoom {

    namespace {

        constexpr double redWeight = 0.2126; // Rec. 709
        constexpr double greenWeight = 0.7152;
        constexpr double blueWeight = 0.0722;
        constexpr double channelMax = 255.0;

        void requireGrid(const ThumbnailSet& set, GridSize grid)
        {
            if (grid.columns == 0 || grid.rows == 0 || grid.columns > set.columns || grid.rows > set.rows) throw std::invalid_argument("the grid must have at least one cell and no more than the thumbnail's " + std::to_string(set.columns) + " by " + std::to_string(set.rows));
        }

        // The cells of the thumbnail that the cell `index` of `count` covers, along one side: [begin, end).
        std::pair<uint32_t, uint32_t> span(uint32_t index, uint32_t count, uint32_t native)
        {
            return {static_cast<uint32_t>(static_cast<uint64_t>(index) * native / count), static_cast<uint32_t>(static_cast<uint64_t>(index + 1) * native / count)};
        }

        template <typename Visit>
        void forEachCellOf(GridSize grid, uint32_t columns, uint32_t rows, Visit&& visit)
        {
            for (uint32_t gy = 0; gy < grid.rows; ++gy) {
                const auto [y0, y1] = span(gy, grid.rows, rows);
                for (uint32_t gx = 0; gx < grid.columns; ++gx) {
                    const auto [x0, x1] = span(gx, grid.columns, columns);
                    visit(gx, gy, x0, x1, y0, y1);
                }
            }
        }

        double median(std::vector<double>& values)
        {
            if (values.empty()) return 0.0;
            const auto middle = values.begin() + static_cast<std::ptrdiff_t>(values.size() / 2);
            std::nth_element(values.begin(), middle, values.end());
            return *middle;
        }

    } // namespace

    double encodedLuma(const uint8_t* pixel) noexcept
    {
        return (redWeight * pixel[0] + greenWeight * pixel[1] + blueWeight * pixel[2]) / channelMax;
    }

    std::vector<float> lumaGrid(const ThumbnailSet& set, GridSize grid)
    {
        requireGrid(set, grid);
        const size_t cells = static_cast<size_t>(grid.columns) * grid.rows;
        std::vector<float> values(set.frames.size() * cells);
        for (size_t frame = 0; frame < set.frames.size(); ++frame) {
            const uint8_t* pixels = set.grid(frame);
            float* out = values.data() + frame * cells;
            forEachCellOf(grid, set.columns, set.rows, [&](uint32_t gx, uint32_t gy, uint32_t x0, uint32_t x1, uint32_t y0, uint32_t y1) {
                double sum = 0.0;
                for (uint32_t y = y0; y < y1; ++y) for (uint32_t x = x0; x < x1; ++x) sum += encodedLuma(pixels + (static_cast<size_t>(y) * set.columns + x) * 4);
                out[static_cast<size_t>(gy) * grid.columns + gx] = static_cast<float>(sum / (static_cast<double>(x1 - x0) * (y1 - y0)));
            });
        }
        return values;
    }

    TemporalResult analyzeTemporal(const ThumbnailSet& set, GridSize grid, double threshold)
    {
        const std::vector<float> luma = lumaGrid(set, grid);
        const size_t cells = static_cast<size_t>(grid.columns) * grid.rows;
        TemporalResult result;
        result.grid = grid;
        result.framesLooked = set.frames.size();

        std::map<uint64_t, FrameChange> byFrame;
        std::vector<CellChange> jumped;
        std::vector<double> changes;
        for (size_t cell = 0; cell < cells; ++cell) {
            changes.clear();
            std::vector<size_t> at; // the frame index of each change
            for (size_t frame = 1; frame < set.frames.size(); ++frame) {
                if (set.frames[frame] != set.frames[frame - 1] + 1) continue; // a gap is not a change from one frame to the next
                changes.push_back(std::fabs(static_cast<double>(luma[frame * cells + cell]) - luma[(frame - 1) * cells + cell]));
                at.push_back(frame);
            }
            if (cell == 0) result.changesLooked = changes.size();
            CellChange change;
            change.x = static_cast<uint32_t>(cell % grid.columns);
            change.y = static_cast<uint32_t>(cell / grid.columns);
            std::vector<double> sorted = changes;
            change.typicalChange = median(sorted);
            for (size_t i = 0; i < changes.size(); ++i) {
                if (changes[i] > change.maxChange) {
                    change.maxChange = changes[i];
                    change.frame = set.frames[at[i]];
                }
                if (changes[i] > threshold && changes[i] > jumpOverTypicalChange * change.typicalChange) {
                    ++change.jumpCount;
                    if (change.jumps.size() < maxJumpsPerCell) change.jumps.push_back(set.frames[at[i]]);
                    FrameChange& frameChange = byFrame[set.frames[at[i]]];
                    frameChange.frame = set.frames[at[i]];
                    ++frameChange.cells;
                    frameChange.maxChange = std::max(frameChange.maxChange, changes[i]);
                }
            }
            if (change.jumpCount > 0) jumped.push_back(std::move(change));
        }

        std::sort(jumped.begin(), jumped.end(), [](const CellChange& a, const CellChange& b) { return a.maxChange > b.maxChange; });
        result.cellsOver = jumped.size();
        if (jumped.size() > maxCellsListed) jumped.resize(maxCellsListed);
        result.cells = std::move(jumped);
        result.framesOver = byFrame.size();
        for (const auto& [frame, change] : byFrame) {
            if (result.frames.size() == maxFramesListed) break;
            result.frames.push_back(change);
        }
        return result;
    }

    DiffResult diffGrids(const uint8_t* a, const uint8_t* b, uint32_t columns, uint32_t rows, GridSize grid, size_t limit)
    {
        if (grid.columns == 0 || grid.rows == 0 || grid.columns > columns || grid.rows > rows) throw std::invalid_argument("the grid must have at least one cell and no more than the thumbnail's");
        DiffResult result;
        result.grid = grid;
        std::vector<RegionDifference> regions;
        double sumAbsolute = 0.0;
        forEachCellOf(grid, columns, rows, [&](uint32_t gx, uint32_t gy, uint32_t x0, uint32_t x1, uint32_t y0, uint32_t y1) {
            double lumaA = 0.0;
            double lumaB = 0.0;
            double channelsA[3] = {};
            double channelsB[3] = {};
            for (uint32_t y = y0; y < y1; ++y) {
                for (uint32_t x = x0; x < x1; ++x) {
                    const size_t offset = (static_cast<size_t>(y) * columns + x) * 4;
                    lumaA += encodedLuma(a + offset);
                    lumaB += encodedLuma(b + offset);
                    for (size_t c = 0; c < 3; ++c) {
                        channelsA[c] += a[offset + c];
                        channelsB[c] += b[offset + c];
                    }
                }
            }
            const double count = static_cast<double>(x1 - x0) * (y1 - y0);
            RegionDifference difference;
            difference.x = gx;
            difference.y = gy;
            difference.lumaChange = (lumaB - lumaA) / count;
            for (size_t c = 0; c < 3; ++c) difference.colorChange = std::max(difference.colorChange, std::fabs(channelsB[c] - channelsA[c]) / count / channelMax);
            sumAbsolute += std::fabs(difference.lumaChange);
            result.maxLumaChange = std::max(result.maxLumaChange, std::fabs(difference.lumaChange));
            if (difference.colorChange > 0.0) regions.push_back(difference);
        });
        result.meanLumaChange = sumAbsolute / (static_cast<double>(grid.columns) * grid.rows);
        result.regionsOver = regions.size();
        std::sort(regions.begin(), regions.end(), [](const RegionDifference& l, const RegionDifference& r) { return l.colorChange > r.colorChange; });
        if (regions.size() > limit) regions.resize(limit);
        result.regions = std::move(regions);
        return result;
    }

    StableResult analyzeStable(const ThumbnailSet& set, const CellRect& region, double maxDelta)
    {
        if (region.width == 0 || region.height == 0 || region.x + region.width > set.columns || region.y + region.height > set.rows) throw std::invalid_argument("the region must lie inside the thumbnail's grid");
        StableResult result;
        double previous = 0.0;
        for (size_t frame = 0; frame < set.frames.size(); ++frame) {
            const uint8_t* pixels = set.grid(frame);
            double sum = 0.0;
            for (uint32_t y = region.y; y < region.y + region.height; ++y) for (uint32_t x = region.x; x < region.x + region.width; ++x) sum += encodedLuma(pixels + (static_cast<size_t>(y) * set.columns + x) * 4);
            const double mean = sum / (static_cast<double>(region.width) * region.height);
            if (frame > 0 && set.frames[frame] == set.frames[frame - 1] + 1) {
                ++result.changesLooked;
                const double change = std::fabs(mean - previous);
                if (change > result.maxChange) {
                    result.maxChange = change;
                    result.frame = set.frames[frame];
                }
            }
            previous = mean;
        }
        result.stable = result.maxChange <= maxDelta;
        return result;
    }

} // Zoom

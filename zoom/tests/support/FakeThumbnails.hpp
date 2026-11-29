#pragma once

// A thumbnail host for the tests of the analyze methods: frames of a small grid made by a function, so a test says what happened in which cell and frame in one line.

#include <functional>
#include <vector>
#include "zoom/server/analyze/ThumbnailHost.hpp"

namespace ZoomTest {

    // The grey (0 to 255) of a cell (x, y) in a frame.
    using Brightness = std::function<uint8_t(uint64_t frame, uint32_t x, uint32_t y)>;

    inline Zoom::ThumbnailSet makeThumbnails(uint32_t columns, uint32_t rows, uint64_t first, uint64_t last, const Brightness& brightness)
    {
        Zoom::ThumbnailSet set;
        set.columns = columns;
        set.rows = rows;
        for (uint64_t frame = first; frame <= last; ++frame) {
            set.frames.push_back(frame);
            for (uint32_t y = 0; y < rows; ++y) {
                for (uint32_t x = 0; x < columns; ++x) {
                    const uint8_t value = brightness(frame, x, y);
                    set.pixels.insert(set.pixels.end(), {value, value, value, 255});
                }
            }
        }
        return set;
    }

    struct FakeThumbnails final : Zoom::ThumbnailHost {
        Zoom::ThumbnailSet frames;
        std::string reason;
        bool thumbnailsOn{true};

        std::string unsupportedReason() const override { return reason; }
        Zoom::ThumbnailInfo info() const override
        {
            Zoom::ThumbnailInfo info;
            info.columns = frames.columns;
            info.rows = frames.rows;
            info.count = frames.frames.size();
            info.on = thumbnailsOn;
            if (!frames.frames.empty()) {
                info.oldest = frames.frames.front();
                info.newest = frames.frames.back();
            }
            return info;
        }
        Zoom::ThumbnailSet fetch(uint64_t from, uint64_t to) const override
        {
            Zoom::ThumbnailSet set;
            set.columns = frames.columns;
            set.rows = frames.rows;
            for (size_t i = 0; i < frames.frames.size(); ++i) {
                if (frames.frames[i] < from || frames.frames[i] > to) continue;
                set.frames.push_back(frames.frames[i]);
                set.pixels.insert(set.pixels.end(), frames.grid(i), frames.grid(i) + frames.cellCount() * 4);
            }
            return set;
        }
    };

} // namespace ZoomTest

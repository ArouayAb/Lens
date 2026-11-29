#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include "zoom/server/analyze/Thumbnails.hpp"

namespace Zoom {

    // What the analyze methods need from an engine, and nothing more: the frame thumbnails it remembers. The engine implements it (for Lens: internal/engine/zoom/ZoomThumbnailAdapter.hpp, over the ring of thumbnails); the
    // tests implement it with a small fake. Called on the engine's thread, between two frames: the set it gives is a copy, so the engine goes on while the analysis reads it.
    struct ThumbnailInfo {
        uint32_t columns{0};
        uint32_t rows{0};
        size_t count{0};                    // the frames remembered
        std::optional<uint64_t> oldest;     // none when it remembers none
        std::optional<uint64_t> newest;
        bool on{false};                     // whether a thumbnail is being made now (the topic `frame.thumbnail` runs from Watch)
    };

    class ThumbnailHost {
    public:
        virtual ~ThumbnailHost() = default;
        // Empty when thumbnails can be made; otherwise why not (for example "this engine draws nothing"). The methods then answer `unsupported` with this text.
        [[nodiscard]] virtual std::string unsupportedReason() const = 0;
        [[nodiscard]] virtual ThumbnailInfo info() const = 0;
        // The thumbnails of the frames from `from` to `to`, inclusive, that it still remembers.
        [[nodiscard]] virtual ThumbnailSet fetch(uint64_t from, uint64_t to) const = 0;
    };

} // Zoom

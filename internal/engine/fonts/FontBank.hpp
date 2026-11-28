#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <utility>
#include "engine/fonts/OverlayFont.hpp"

namespace Lens::Internal {

    // The fonts that were baked, by font and size, so that a size used every frame is baked once. Text is drawn at any size, so over time many are asked for;
    // those not used for a while are dropped when there are too many. Plain CPU work: the pictures go to the GPU in the overlay renderer's atlas.
    class FontBank {
    public:
        // The sizes that can be baked (in pixels): smaller or larger ones are brought to these.
        static constexpr int smallestHeight = 4;
        static constexpr int largestHeight = 256;
        // More fonts than this are kept only while they are used.
        static constexpr size_t keepAtMost = 32;

        [[nodiscard]] static int clampHeight(int pixelHeight);

        // The font at this size, baked the first time. The reference stays valid for the rest of the frame (until nextFrame), as long as it is used in it.
        const OverlayFont& font(const std::shared_ptr<const FontFace>& face, int pixelHeight);

        // A frame is over: if there are more fonts than keepAtMost, the ones that were used longest ago and not in the frame that ended go.
        void nextFrame();

        [[nodiscard]] size_t size() const noexcept { return entries_.size(); }

    private:
        struct Entry {
            std::unique_ptr<OverlayFont> font;
            uint64_t lastUsed{0};
        };
        std::map<std::pair<uint64_t, int>, Entry> entries_; // by the face's id and the height
        uint64_t frame_{1};
    };

} // Lens::Internal

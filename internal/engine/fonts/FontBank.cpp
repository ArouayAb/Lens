#include "engine/fonts/FontBank.hpp"

#include <algorithm>

namespace Lens::Internal {

    int FontBank::clampHeight(int pixelHeight)
    {
        return std::clamp(pixelHeight, smallestHeight, largestHeight);
    }

    const OverlayFont& FontBank::font(const std::shared_ptr<const FontFace>& face, int pixelHeight)
    {
        const int height = clampHeight(pixelHeight);
        const std::pair<uint64_t, int> key{face->id(), height};
        auto found = entries_.find(key);
        if (found == entries_.end()) {
            found = entries_.emplace(key, Entry{std::make_unique<OverlayFont>(face, height), frame_}).first;
        }
        found->second.lastUsed = frame_;
        return *found->second.font;
    }

    void FontBank::nextFrame()
    {
        while (entries_.size() > keepAtMost) {
            auto oldest = entries_.end();
            for (auto it = entries_.begin(); it != entries_.end(); ++it) {
                if (it->second.lastUsed < frame_ && (oldest == entries_.end() || it->second.lastUsed < oldest->second.lastUsed)) oldest = it;
            }
            if (oldest == entries_.end()) break; // all of them were used in this frame
            entries_.erase(oldest);
        }
        ++frame_;
    }

} // Lens::Internal

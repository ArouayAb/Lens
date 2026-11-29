#include "engine/thumbnail/ThumbnailRing.hpp"

#include <algorithm>
#include <cstring>

namespace Lens::Internal {

    double thumbnailMeanLuma(std::span<const uint8_t> pixels) noexcept
    {
        constexpr double redWeight = 0.2126; // Rec. 709
        constexpr double greenWeight = 0.7152;
        constexpr double blueWeight = 0.0722;
        constexpr double channelMax = 255.0;
        double sum = 0.0;
        size_t cells = 0;
        for (size_t at = 0; at + thumbnailChannels <= pixels.size(); at += thumbnailChannels, ++cells) sum += redWeight * pixels[at] + greenWeight * pixels[at + 1] + blueWeight * pixels[at + 2];
        return cells == 0 ? 0.0 : sum / (static_cast<double>(cells) * channelMax);
    }

    ThumbnailRing::ThumbnailRing(size_t capacityBytes) : slots_(std::max<size_t>(1, capacityBytes / thumbnailBytes)), frames_(slots_, 0), bytes_(slots_ * thumbnailBytes) {}

    bool ThumbnailRing::add(uint64_t frame, std::span<const uint8_t> pixels)
    {
        if (pixels.size() != thumbnailBytes) return false;
        if (count_ > 0 && frame <= newest()) return false;
        size_t slot;
        if (count_ < slots_) {
            slot = slotOf(count_);
            ++count_;
        } else {
            slot = first_; // the oldest frame goes
            first_ = (first_ + 1) % slots_;
        }
        frames_[slot] = frame;
        std::memcpy(bytes_.data() + slot * thumbnailBytes, pixels.data(), thumbnailBytes);
        return true;
    }

    size_t ThumbnailRing::lowerBound(uint64_t frame) const noexcept
    {
        size_t low = 0;
        size_t high = count_;
        while (low < high) {
            const size_t middle = low + (high - low) / 2;
            if (frames_[slotOf(middle)] < frame) low = middle + 1;
            else high = middle;
        }
        return low;
    }

    std::span<const uint8_t> ThumbnailRing::pixels(uint64_t frame) const noexcept
    {
        const size_t index = lowerBound(frame);
        if (index == count_ || frames_[slotOf(index)] != frame) return {};
        return {bytes_.data() + slotOf(index) * thumbnailBytes, thumbnailBytes};
    }

    ThumbnailRing::Snapshot ThumbnailRing::snapshot(uint64_t from, uint64_t to) const
    {
        Snapshot result;
        if (count_ == 0 || to < from) return result;
        for (size_t index = lowerBound(from); index < count_ && frames_[slotOf(index)] <= to; ++index) {
            const size_t slot = slotOf(index);
            result.frames.push_back(frames_[slot]);
            const uint8_t* begin = bytes_.data() + slot * thumbnailBytes;
            result.pixels.insert(result.pixels.end(), begin, begin + thumbnailBytes);
        }
        return result;
    }

} // Lens::Internal

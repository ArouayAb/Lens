#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace Lens::Internal {

    // The size of the frame thumbnail: a small grid of the final picture, one pixel for each cell (red, green, blue as 8-bit sRGB, and alpha, always 255). About 9 KB a frame.
    inline constexpr uint32_t thumbnailColumns = 64;
    inline constexpr uint32_t thumbnailRows = 36;
    inline constexpr uint32_t thumbnailChannels = 4;
    inline constexpr size_t thumbnailBytes = static_cast<size_t>(thumbnailColumns) * thumbnailRows * thumbnailChannels;

    // The metric topic that is on while thumbnails are made (the renderer registers it, the inspection server asks whether it runs).
    inline constexpr const char* thumbnailTopicName = "frame.thumbnail";

    // How much the ring keeps: about ten seconds at 60 frames a second.
    inline constexpr size_t thumbnailRingBytes = 6u * 1024u * 1024u;

    // The mean brightness of a thumbnail (luma of the encoded values, 0 to 1): one number that tells whether the picture got lighter or darker.
    [[nodiscard]] double thumbnailMeanLuma(std::span<const uint8_t> pixels) noexcept;

    // The thumbnails of the last frames, oldest dropped first when the byte limit is reached. Frames come in rising order but may have gaps (the thumbnail was off for a while). Not thread safe: the engine's
    // thread writes it and the inspection server reads it there, between two frames.
    class ThumbnailRing {
    public:
        explicit ThumbnailRing(size_t capacityBytes = thumbnailRingBytes);

        // Keeps the pixels of `frame` (thumbnailBytes of them). A frame that is not newer than the newest one kept is refused (returns false): the frames of a run are numbered in order.
        bool add(uint64_t frame, std::span<const uint8_t> pixels);

        [[nodiscard]] size_t size() const noexcept { return count_; }
        [[nodiscard]] size_t capacityFrames() const noexcept { return slots_; }
        [[nodiscard]] size_t bytesUsed() const noexcept { return count_ * thumbnailBytes; }
        [[nodiscard]] bool empty() const noexcept { return count_ == 0; }
        // The oldest and the newest frame kept (the ring must not be empty).
        [[nodiscard]] uint64_t oldest() const noexcept { return frames_[first_]; }
        [[nodiscard]] uint64_t newest() const noexcept { return frames_[(first_ + count_ - 1) % slots_]; }

        // The pixels of a frame, or an empty span when it is not kept. Valid until the next add.
        [[nodiscard]] std::span<const uint8_t> pixels(uint64_t frame) const noexcept;

        // The frames kept from `from` to `to` inclusive, as one copy: the numbers of the frames in order, and their pixels one after the other.
        struct Snapshot {
            std::vector<uint64_t> frames;
            std::vector<uint8_t> pixels;
        };
        [[nodiscard]] Snapshot snapshot(uint64_t from, uint64_t to) const;

        void clear() noexcept { first_ = count_ = 0; }

    private:
        [[nodiscard]] size_t slotOf(size_t index) const noexcept { return (first_ + index) % slots_; }
        // The position (0 is the oldest) of the first kept frame that is not before `frame`.
        [[nodiscard]] size_t lowerBound(uint64_t frame) const noexcept;

        size_t slots_;
        size_t first_{0};
        size_t count_{0};
        std::vector<uint64_t> frames_;
        std::vector<uint8_t> bytes_;
    };

} // Lens::Internal

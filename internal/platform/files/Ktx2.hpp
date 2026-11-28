#pragma once

#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>
#include "rhi/Types.hpp"

namespace Lens {

    // A texture compressed ahead of time, as it comes out of a KTX2 file: every mip level in blocks, level 0 first, one after the other in `data`.
    struct CompressedImage {
        Rhi::Format format{Rhi::Format::Undefined};
        uint32_t width{0};
        uint32_t height{0};
        std::vector<uint8_t> data;
        std::vector<uint64_t> levels; // the size in bytes of each level, in the order of `data`
    };

    // Reads a KTX2 file (the Khronos texture container, https://registry.khronos.org/KTX/specs/2.0/ktxspec.v2.html) that holds one flat picture in an ASTC 4x4 or 6x6 format, with all its mip
    // levels and no supercompression. Throws std::runtime_error saying what is wrong with the bytes (a wrong format, a level that is cut short, sizes that do not add up).
    [[nodiscard]] CompressedImage parseKtx2(std::span<const uint8_t> bytes);
    [[nodiscard]] CompressedImage loadKtx2(const std::filesystem::path& path);

    // The bytes of a KTX2 file for the image, with a data format descriptor as the specification asks (so other tools can read it). Throws std::invalid_argument if the image is not consistent
    // (a format that is not compressed, a level of the wrong size).
    [[nodiscard]] std::vector<uint8_t> writeKtx2(const CompressedImage& image);

    // Whether the file next to a picture exists: `wall.jpg` is replaced by `wall.ktx2` when that is there (the compressed copy made by the texture tool).
    [[nodiscard]] std::filesystem::path compressedSibling(const std::filesystem::path& picture);

} // Lens

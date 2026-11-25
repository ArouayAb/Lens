#pragma once

#include <lens/common/Geometry.hpp>
#include <cstdint>
#include <filesystem>
#include <span>

namespace Lens {

    // Reads PNG, JPEG, BMP, TGA and more. The result always has 4 bytes per pixel (RGBA).
    [[nodiscard]] ImageData loadImage(const std::filesystem::path& path);

    // Decodes an image that is already in memory (for example embedded in a glTF binary).
    [[nodiscard]] ImageData loadImageFromMemory(std::span<const uint8_t> bytes);

    void savePng(const std::filesystem::path& path, const ImageData& image);

    // Chooses the format from the extension: ".ppm" writes a raw RGB image (handy for comparing pixels
    // exactly), anything else writes a PNG.
    void saveImage(const std::filesystem::path& path, const ImageData& image);

} // Lens

#pragma once

#include <lens/common/Geometry.hpp>
#include <filesystem>

namespace Lens {

    // Reads PNG, JPEG, BMP, TGA and more. The result always has 4 bytes per pixel (RGBA).
    [[nodiscard]] ImageData loadImage(const std::filesystem::path& path);

    void savePng(const std::filesystem::path& path, const ImageData& image);

    // Chooses the format from the extension: ".ppm" writes a raw RGB image (handy for comparing pixels
    // exactly), anything else writes a PNG.
    void saveImage(const std::filesystem::path& path, const ImageData& image);

} // Lens

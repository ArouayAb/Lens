#pragma once

#include <lens/core/Geometry.hpp>
#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>

namespace Lens {

    // Reads PNG, JPEG, BMP, TGA and more. The result always has 4 bytes per pixel (RGBA).
    [[nodiscard]] ImageData loadImage(const std::filesystem::path& path);

    // Decodes an image that is already in memory (for example embedded in a glTF binary).
    [[nodiscard]] ImageData loadImageFromMemory(std::span<const uint8_t> bytes);

    // A picture with light of any brightness (a Radiance .hdr file): three floats per pixel, red, green, blue, row by row from the top.
    struct HdrImage {
        uint32_t width{0};
        uint32_t height{0};
        std::vector<float> rgb;
    };

    // Reads a Radiance .hdr file. Throws std::runtime_error naming the file if it cannot be read.
    [[nodiscard]] HdrImage loadHdrImage(const std::filesystem::path& path);

    // The picture in the Radiance way of keeping light in four bytes a pixel: the three colours and a shared exponent (RGBE). It fits in an ordinary
    // 8-bit texture, and the shader turns it back into floats (see envequirect.frag): rgb * 2^(e - 136).
    [[nodiscard]] std::vector<uint8_t> encodeRgbe(const HdrImage& image);

    void savePng(const std::filesystem::path& path, const ImageData& image);

    // The picture as the bytes of a PNG file, in memory. Throws std::runtime_error if it cannot be encoded.
    [[nodiscard]] std::vector<uint8_t> encodePng(const ImageData& image);

    // Chooses the format from the extension: ".ppm" writes a raw RGB image (handy for comparing pixels
    // exactly), anything else writes a PNG.
    void saveImage(const std::filesystem::path& path, const ImageData& image);

} // Lens

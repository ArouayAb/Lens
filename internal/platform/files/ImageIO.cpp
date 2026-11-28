// The one translation unit that contains the stb implementations.
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image.h>
#include <stb_image_write.h>

#include "platform/files/ImageIO.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <string>
#include "util/files/Pixels.hpp"

namespace Lens {

    ImageData loadImage(const std::filesystem::path& path)
    {
        int width = 0;
        int height = 0;
        int channels = 0;
        stbi_uc* data = stbi_load(path.string().c_str(), &width, &height, &channels, 4); // force RGBA
        if (data == nullptr) {
            throw std::runtime_error("Failed to load image " + path.string() + ": " + stbi_failure_reason());
        }

        ImageData image;
        image.width = static_cast<uint32_t>(width);
        image.height = static_cast<uint32_t>(height);
        image.pixels.assign(data, data + Internal::rgbaByteCount(static_cast<size_t>(width), static_cast<size_t>(height)));
        stbi_image_free(data);
        return image;
    }

    ImageData loadImageFromMemory(std::span<const uint8_t> bytes)
    {
        int width = 0;
        int height = 0;
        int channels = 0;
        stbi_uc* data = stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &width, &height, &channels, 4);
        if (data == nullptr) {
            throw std::runtime_error(std::string("Failed to decode image: ") + stbi_failure_reason());
        }
        ImageData image;
        image.width = static_cast<uint32_t>(width);
        image.height = static_cast<uint32_t>(height);
        image.pixels.assign(data, data + Internal::rgbaByteCount(static_cast<size_t>(width), static_cast<size_t>(height)));
        stbi_image_free(data);
        return image;
    }

    HdrImage loadHdrImage(const std::filesystem::path& path)
    {
        int width = 0;
        int height = 0;
        int channels = 0;
        float* pixels = stbi_loadf(path.string().c_str(), &width, &height, &channels, 3);
        if (pixels == nullptr) {
            throw std::runtime_error("Cannot read the HDR image " + path.string() + ": " + stbi_failure_reason());
        }
        HdrImage image;
        image.width = static_cast<uint32_t>(width);
        image.height = static_cast<uint32_t>(height);
        image.rgb.assign(pixels, pixels + static_cast<size_t>(width) * static_cast<size_t>(height) * 3);
        stbi_image_free(pixels);
        return image;
    }

    std::vector<uint8_t> encodeRgbe(const HdrImage& image)
    {
        const size_t count = static_cast<size_t>(image.width) * image.height;
        std::vector<uint8_t> bytes(count * 4, 0);
        for (size_t i = 0; i < count; ++i) {
            const float r = image.rgb[i * 3];
            const float g = image.rgb[i * 3 + 1];
            const float b = image.rgb[i * 3 + 2];
            const float brightest = std::max(r, std::max(g, b));
            if (!(brightest > 1e-32f)) continue; // black (or not a number): all zero bytes
            int exponent = 0;
            const float scale = std::frexp(brightest, &exponent) * 256.0f / brightest;
            bytes[i * 4] = static_cast<uint8_t>(std::max(r, 0.0f) * scale);
            bytes[i * 4 + 1] = static_cast<uint8_t>(std::max(g, 0.0f) * scale);
            bytes[i * 4 + 2] = static_cast<uint8_t>(std::max(b, 0.0f) * scale);
            bytes[i * 4 + 3] = static_cast<uint8_t>(exponent + 128);
        }
        return bytes;
    }

    void savePng(const std::filesystem::path& path, const ImageData& image)
    {
        const int stride = static_cast<int>(image.width) * 4;
        const int ok = stbi_write_png(path.string().c_str(), static_cast<int>(image.width), static_cast<int>(image.height),
                                      4, image.pixels.data(), stride);
        if (ok == 0) {
            throw std::runtime_error("Failed to write " + path.string());
        }
    }

    std::vector<uint8_t> encodePng(const ImageData& image)
    {
        std::vector<uint8_t> bytes;
        const auto append = [](void* context, void* data, int size) {
            auto* out = static_cast<std::vector<uint8_t>*>(context);
            const auto* begin = static_cast<const uint8_t*>(data);
            out->insert(out->end(), begin, begin + size);
        };
        const int ok = stbi_write_png_to_func(append, &bytes, static_cast<int>(image.width), static_cast<int>(image.height), 4, image.pixels.data(), static_cast<int>(image.width) * 4);
        if (ok == 0) throw std::runtime_error("Failed to encode a PNG");
        return bytes;
    }

    void saveImage(const std::filesystem::path& path, const ImageData& image)
    {
        if (path.extension() != ".ppm") {
            savePng(path, image);
            return;
        }

        std::ofstream file(path, std::ios::binary);
        if (!file) {
            throw std::runtime_error("Failed to write " + path.string());
        }
        file << "P6\n" << image.width << ' ' << image.height << "\n255\n";
        for (size_t i = 0; i < image.pixels.size(); i += 4) { // drop the alpha channel
            file.write(reinterpret_cast<const char*>(&image.pixels[i]), 3);
        }
    }

} // Lens

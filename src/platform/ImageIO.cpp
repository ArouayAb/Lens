// The one translation unit that contains the stb implementations.
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image.h>
#include <stb_image_write.h>

#include <lens/platform/ImageIO.hpp>

#include <fstream>
#include <stdexcept>
#include <string>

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
        image.pixels.assign(data, data + static_cast<size_t>(width) * static_cast<size_t>(height) * 4);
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
        image.pixels.assign(data, data + static_cast<size_t>(width) * static_cast<size_t>(height) * 4);
        stbi_image_free(data);
        return image;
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

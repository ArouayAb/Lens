#include "engine/assets/TextureSource.hpp"

#include <algorithm>
#include "platform/files/ImageIO.hpp"
#include "util/diagnostics/Log.hpp"

namespace Lens::Internal {

    TextureSource readTextureSource(const std::filesystem::path& picture)
    {
        TextureSource source;
        source.original = picture;
        if (const std::filesystem::path sibling = compressedSibling(picture); !sibling.empty()) {
            try {
                source.compressed = loadKtx2(sibling);
                return source;
            } catch (const std::exception& problem) {
                LENS_LOG(warn, "The compressed texture {} is not used: {}", sibling.string(), problem.what());
            }
        }
        source.image = loadImage(picture);
        return source;
    }

    namespace {

        ImageData halved(const ImageData& in)
        {
            ImageData out;
            out.width = std::max(in.width / 2, 1u);
            out.height = std::max(in.height / 2, 1u);
            out.pixels.resize(static_cast<size_t>(out.width) * out.height * 4);
            for (uint32_t y = 0; y < out.height; ++y) {
                for (uint32_t x = 0; x < out.width; ++x) {
                    const uint32_t x0 = std::min(x * 2, in.width - 1), x1 = std::min(x * 2 + 1, in.width - 1);
                    const uint32_t y0 = std::min(y * 2, in.height - 1), y1 = std::min(y * 2 + 1, in.height - 1);
                    for (uint32_t c = 0; c < 4; ++c) {
                        const unsigned sum = in.pixels[(static_cast<size_t>(y0) * in.width + x0) * 4 + c] + in.pixels[(static_cast<size_t>(y0) * in.width + x1) * 4 + c] +
                                             in.pixels[(static_cast<size_t>(y1) * in.width + x0) * 4 + c] + in.pixels[(static_cast<size_t>(y1) * in.width + x1) * 4 + c];
                        out.pixels[(static_cast<size_t>(y) * out.width + x) * 4 + c] = static_cast<uint8_t>((sum + 2) / 4);
                    }
                }
            }
            return out;
        }

        constexpr uint32_t smallestSide = 4;

    } // namespace

    int reduceTextureSource(TextureSource& source, int skip)
    {
        int left = 0;
        if (source.compressed) {
            CompressedImage& image = *source.compressed;
            while (left < skip && image.levels.size() > 1 && std::min(image.width, image.height) / 2 >= smallestSide) {
                image.data.erase(image.data.begin(), image.data.begin() + static_cast<std::ptrdiff_t>(image.levels.front()));
                image.levels.erase(image.levels.begin());
                image.width = std::max(image.width / 2, 1u);
                image.height = std::max(image.height / 2, 1u);
                ++left;
            }
            return left;
        }
        while (left < skip && std::min(source.image.width, source.image.height) / 2 >= smallestSide) {
            source.image = halved(source.image);
            ++left;
        }
        return left;
    }

    TextureSource textureSourceFromPixels(ImageData image)
    {
        TextureSource source;
        source.image = std::move(image);
        return source;
    }

} // Lens::Internal

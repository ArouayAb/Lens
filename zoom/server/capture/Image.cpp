#include "zoom/server/capture/Image.hpp"

#include <cstring>
#include <stdexcept>
#include <string>

namespace Zoom {

    bool contains(const Image& image, const Rect& rect) noexcept
    {
        if (rect.width == 0 || rect.height == 0) return false;
        // Written so that x + width cannot overflow.
        return rect.x < image.width && rect.y < image.height && rect.width <= image.width - rect.x && rect.height <= image.height - rect.y;
    }

    Image crop(const Image& image, const Rect& rect)
    {
        if (!contains(image, rect)) {
            throw std::invalid_argument("the rectangle (x " + std::to_string(rect.x) + ", y " + std::to_string(rect.y) + ", " + std::to_string(rect.width) + " by " + std::to_string(rect.height) + ") is not inside the picture, which is " +
                                        std::to_string(image.width) + " by " + std::to_string(image.height));
        }
        Image part;
        part.width = rect.width;
        part.height = rect.height;
        part.rgba.resize(static_cast<size_t>(rect.width) * rect.height * 4);
        for (uint32_t row = 0; row < rect.height; ++row) {
            const uint8_t* from = image.rgba.data() + ((static_cast<size_t>(rect.y) + row) * image.width + rect.x) * 4;
            std::memcpy(part.rgba.data() + static_cast<size_t>(row) * rect.width * 4, from, static_cast<size_t>(rect.width) * 4);
        }
        return part;
    }

    std::array<uint8_t, 4> pixelAt(const Image& image, uint32_t x, uint32_t y) noexcept
    {
        const uint8_t* p = image.rgba.data() + (static_cast<size_t>(y) * image.width + x) * 4;
        return {p[0], p[1], p[2], p[3]};
    }

} // Zoom

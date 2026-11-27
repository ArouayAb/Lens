#pragma once

#include <cstddef>

namespace Lens::Internal {

    // Pictures are made of pixels of four bytes (red, green, blue, alpha, 8 bits each) everywhere in Lens: image files, textures, readbacks.
    inline constexpr size_t bytesPerPixel = 4;

    // How many bytes a picture of this size takes. (The arguments are `size_t` so that the multiplication cannot overflow a 32-bit number.)
    [[nodiscard]] constexpr size_t rgbaByteCount(size_t width, size_t height)
    {
        return width * height * bytesPerPixel;
    }

} // Lens::Internal

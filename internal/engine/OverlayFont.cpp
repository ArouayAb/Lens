#include "engine/OverlayFont.hpp"
#include "util/Log.hpp"

#define STB_TRUETYPE_IMPLEMENTATION
#include <stb_truetype.h>

#include <cmath>
#include <stdexcept>
#include <vector>

// The font file, embedded by cmake/EmbedBinary.cmake.
namespace Lens::Internal {
    extern const unsigned char embeddedFontData[];
    extern const unsigned long embeddedFontDataSize;
}

namespace Lens::Internal {

    OverlayFont::OverlayFont(int pixelHeight) : pixelHeight_(pixelHeight)
    {
        LENS_LOG_BEGIN(debug, "OverlayFont::OverlayFont", pixelHeight);
        if (pixelHeight < 4) {
            throw std::invalid_argument("The overlay font needs a size of at least 4 pixels");
        }

        stbtt_fontinfo info;
        if (stbtt_InitFont(&info, embeddedFontData, stbtt_GetFontOffsetForIndex(embeddedFontData, 0)) == 0) {
            throw std::runtime_error("The overlay font inside the library could not be read");
        }

        // Metrics, scaled to the pixel size.
        const float scale = stbtt_ScaleForPixelHeight(&info, static_cast<float>(pixelHeight));
        int ascent = 0;
        int descent = 0;
        int lineGap = 0;
        stbtt_GetFontVMetrics(&info, &ascent, &descent, &lineGap);
        ascent_ = std::round(static_cast<float>(ascent) * scale);
        lineHeight_ = std::round(static_cast<float>(ascent - descent + lineGap) * scale);

        // Bake every character into an alpha bitmap, trying larger atlases until it all fits with room for the solid block.
        std::vector<stbtt_bakedchar> baked(characterCount);
        std::vector<unsigned char> alpha;
        int size = 64;
        for (;; size *= 2) {
            alpha.assign(static_cast<size_t>(size) * static_cast<size_t>(size), 0);
            const int usedRows = stbtt_BakeFontBitmap(embeddedFontData, 0, static_cast<float>(pixelHeight), alpha.data(), size, size,
                                                      firstCharacter, characterCount, baked.data());
            if (usedRows > 0 && usedRows + 4 <= size) break; // all characters fit, and 4 free rows are left at the bottom
            if (size >= 4096) throw std::runtime_error("The overlay font does not fit in an atlas");
        }

        // A 4 x 4 block of solid pixels in the bottom right corner, for rectangles.
        for (int y = size - 4; y < size; ++y) {
            for (int x = size - 4; x < size; ++x) alpha[static_cast<size_t>(y) * static_cast<size_t>(size) + static_cast<size_t>(x)] = 255;
        }

        atlas_ = ImageData{static_cast<uint32_t>(size), static_cast<uint32_t>(size), std::vector<uint8_t>(alpha.size() * 4)};
        for (size_t i = 0; i < alpha.size(); ++i) {
            atlas_.pixels[i * 4 + 0] = atlas_.pixels[i * 4 + 1] = atlas_.pixels[i * 4 + 2] = 255;
            atlas_.pixels[i * 4 + 3] = alpha[i];
        }

        for (int i = 0; i < characterCount; ++i) {
            const stbtt_bakedchar& source = baked[static_cast<size_t>(i)];
            glyphs_[static_cast<size_t>(i)] = {static_cast<float>(source.x0), static_cast<float>(source.y0), static_cast<float>(source.x1),
                                               static_cast<float>(source.y1), source.xoff, source.yoff, source.xadvance};
        }
        advance_ = glyphs_[static_cast<size_t>('0' - firstCharacter)].advance;

        // The middle of the solid block, two pixels in from the edge on every side.
        const auto fsize = static_cast<float>(size);
        solid_ = {fsize - 3.0f, fsize - 3.0f, fsize - 1.0f, fsize - 1.0f, 0, 0, 0};
        LENS_LOG_END(debug, "OverlayFont::OverlayFont");
    }

    const BakedGlyph* OverlayFont::glyph(char character) const
    {
        LENS_LOG_BEGIN(debug, "OverlayFont::glyph", character);
        const int index = static_cast<unsigned char>(character) - firstCharacter;
        LENS_RETURN(debug, "OverlayFont::glyph", index >= 0 && index < characterCount ? &glyphs_[static_cast<size_t>(index)] : nullptr);
    }

    float OverlayFont::textWidth(std::string_view text) const
    {
        LENS_LOG_BEGIN(debug, "OverlayFont::textWidth", text);
        LENS_RETURN(debug, "OverlayFont::textWidth", static_cast<float>(text.size()) * advance_);
    }

} // Lens::Internal

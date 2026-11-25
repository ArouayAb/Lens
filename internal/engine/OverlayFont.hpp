#pragma once

#include <array>
#include "util/Log.hpp"
#include <lens/core/Geometry.hpp>
#include <string_view>

namespace Lens::Internal {

    // One character of a baked font: where its picture is in the atlas (in atlas pixels) and where to draw it relative to
    // the pen position on the baseline.
    struct BakedGlyph {
        float x0{0}, y0{0}, x1{0}, y1{0}; // the rectangle in the atlas
        float xOffset{0}, yOffset{0};      // top left of the picture, from the pen on the baseline (yOffset is negative above it)
        float advance{0};                  // how far the pen moves for the next character
    };

    // The font of the developer overlay (Roboto Mono, embedded in the library), drawn at one size into a texture atlas.
    // Pictures are anti-aliased and meant to be drawn one atlas pixel to one screen pixel, so the text is crisp.
    // Baking is plain CPU work, so it can be tested without a GPU.
    class OverlayFont {
    public:
        static constexpr int firstCharacter = 32; // space
        static constexpr int characterCount = 95; // up to '~'

        // Bakes the font with letters `pixelHeight` pixels from the top of a tall letter to the bottom of a hanging one.
        // Throws std::runtime_error if the font cannot be read.
        explicit OverlayFont(int pixelHeight);

        [[nodiscard]] int pixelHeight() const { return pixelHeight_; }
        [[nodiscard]] float lineHeight() const { return lineHeight_; }  // from one baseline to the next
        [[nodiscard]] float ascent() const { return ascent_; }          // from the top of a line to its baseline
        [[nodiscard]] float advance() const { return advance_; }        // monospace: every character is this wide

        // The picture of a character, or nullptr if the font has none (anything but plain ASCII).
        [[nodiscard]] const BakedGlyph* glyph(char character) const;

        // The atlas: white pixels, with the shape of the letters in the alpha channel. A small solid block in it is
        // used to draw rectangles.
        [[nodiscard]] const ImageData& atlas() const { return atlas_; }
        // A spot inside the solid block, in atlas pixels.
        [[nodiscard]] BakedGlyph solid() const { return solid_; }

        // The width of a line of text in pixels.
        [[nodiscard]] float textWidth(std::string_view text) const;

    private:
        int pixelHeight_;
        float lineHeight_{0};
        float ascent_{0};
        float advance_{0};
        std::array<BakedGlyph, characterCount> glyphs_{};
        BakedGlyph solid_{};
        ImageData atlas_;
    };

} // Lens::Internal

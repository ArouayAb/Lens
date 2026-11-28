#pragma once

#include <array>
#include <cstdint>
#include <lens/core/Geometry.hpp>
#include <memory>
#include <string_view>
#include "engine/fonts/FontFace.hpp"

namespace Lens::Internal {

    // One character of a baked font: where its picture is in the atlas (in atlas pixels) and where to draw it relative to
    // the pen position on the baseline.
    struct BakedGlyph {
        float x0{0}, y0{0}, x1{0}, y1{0}; // the rectangle in the atlas
        float xOffset{0}, yOffset{0};      // top left of the picture, from the pen on the baseline (yOffset is negative above it)
        float advance{0};                  // how far the pen moves for the next character
    };

    // A font (by default Roboto Mono, embedded in the library) drawn at one size into a texture atlas. It is the font of the developer overlay and of the
    // canvas. Pictures are anti-aliased and meant to be drawn one atlas pixel to one screen pixel, so the text is crisp. Each character has its own advance,
    // so proportional fonts work too. Baking is plain CPU work, so it can be tested without a GPU.
    class OverlayFont {
    public:
        static constexpr int firstCharacter = 32; // space
        static constexpr int characterCount = 95; // up to '~'

        // Bakes the font of the library with letters `pixelHeight` pixels from the top of a tall letter to the bottom of a hanging one.
        // Throws std::invalid_argument for a size below 4 pixels and std::runtime_error if the font cannot be baked.
        explicit OverlayFont(int pixelHeight);
        // The same for any font.
        OverlayFont(std::shared_ptr<const FontFace> face, int pixelHeight);

        [[nodiscard]] const std::shared_ptr<const FontFace>& face() const { return face_; }
        // A number that no other baked font has, so a cache can tell a font from one that took its place in memory.
        [[nodiscard]] uint64_t id() const { return id_; }
        [[nodiscard]] int pixelHeight() const { return pixelHeight_; }
        [[nodiscard]] float lineHeight() const { return lineHeight_; }  // from one baseline to the next
        [[nodiscard]] float ascent() const { return ascent_; }          // from the top of a line to its baseline
        [[nodiscard]] float advance() const { return advance_; }        // the width of a "0": every character in a monospace font

        // The picture of a character, or nullptr if the font has none (anything but plain ASCII).
        [[nodiscard]] const BakedGlyph* glyph(char character) const;

        // The atlas: white pixels, with the shape of the letters in the alpha channel. A small solid block in it is
        // used to draw rectangles.
        [[nodiscard]] const ImageData& atlas() const { return atlas_; }
        // A spot inside the solid block, in atlas pixels.
        [[nodiscard]] BakedGlyph solid() const { return solid_; }

        // The width of a line of text in pixels: the advances of its characters added up (a character the font does not have counts as a "0").
        [[nodiscard]] float textWidth(std::string_view text) const;

    private:
        std::shared_ptr<const FontFace> face_;
        uint64_t id_;
        int pixelHeight_;
        float lineHeight_{0};
        float ascent_{0};
        float advance_{0};
        std::array<BakedGlyph, characterCount> glyphs_{};
        BakedGlyph solid_{};
        ImageData atlas_;
    };

    // Where the picture of a font is in the atlas a draw reads: the atlas can hold the pictures of several fonts (one for each font and size in use), so
    // positions in a font's own picture are moved by where that picture starts, and divided by the size of the whole atlas.
    struct GlyphSheet {
        const OverlayFont* font{nullptr};
        float x{0.0f}, y{0.0f};          // where the font's picture starts in the atlas, in atlas pixels
        float width{1.0f}, height{1.0f}; // the size of the whole atlas

        GlyphSheet() = default;
        GlyphSheet(const OverlayFont& alone) : // a font that is the whole atlas (tests, and drawing with one font only)
            font(&alone), width(static_cast<float>(alone.atlas().width)), height(static_cast<float>(alone.atlas().height)) {}
        GlyphSheet(const OverlayFont& placed, float startX, float startY, float atlasWidth, float atlasHeight) :
            font(&placed), x(startX), y(startY), width(atlasWidth), height(atlasHeight) {}
    };

} // Lens::Internal

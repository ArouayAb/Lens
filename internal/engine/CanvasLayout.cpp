#include "engine/CanvasLayout.hpp"

#include <algorithm>
#include <cmath>

namespace Lens::Internal {

    namespace {

        constexpr float solidFontPoints = 12.0f; // the font whose solid block draws the rectangles, in screen units
        constexpr float byteMaximum = 255.0f;

    } // namespace

    int canvasPixelHeight(float size, float pixelsPerUnit)
    {
        const float pixels = std::round(size * pixelsPerUnit);
        return FontBank::clampHeight(static_cast<int>(std::clamp(pixels, 0.0f, static_cast<float>(FontBank::largestHeight))));
    }

    std::vector<std::string_view> splitLines(std::string_view text)
    {
        std::vector<std::string_view> lines;
        size_t start = 0;
        for (;;) {
            const size_t end = text.find('\n', start);
            if (end == std::string_view::npos) {
                lines.push_back(text.substr(start));
                return lines;
            }
            lines.push_back(text.substr(start, end - start));
            start = end + 1;
        }
    }

    TextExtent textExtent(const OverlayFont& font, std::string_view text)
    {
        TextExtent extent;
        const std::vector<std::string_view> lines = splitLines(text);
        for (const std::string_view line : lines) extent.width = std::max(extent.width, font.textWidth(line));
        extent.height = static_cast<float>(lines.size()) * font.lineHeight();
        return extent;
    }

    OverlayColor overlayColorOf(const Color& color)
    {
        const auto channel = [](float value) { return static_cast<uint8_t>(std::lround(std::clamp(value, 0.0f, 1.0f) * byteMaximum)); };
        return {channel(color.r), channel(color.g), channel(color.b), channel(color.a)};
    }

    std::vector<const OverlayFont*> canvasFonts(const std::vector<CanvasItem>& items, float pixelsPerUnit, FontBank& bank)
    {
        std::vector<const OverlayFont*> fonts;
        if (items.empty()) return fonts;
        const auto add = [&](const OverlayFont& font) {
            if (std::find(fonts.begin(), fonts.end(), &font) == fonts.end()) fonts.push_back(&font);
        };
        for (const CanvasItem& item : items) {
            if (item.kind == CanvasItem::Kind::Text) add(bank.font(item.face, canvasPixelHeight(item.size, pixelsPerUnit)));
        }
        add(bank.font(FontFace::builtIn(), canvasPixelHeight(solidFontPoints, pixelsPerUnit)));
        return fonts;
    }

    void buildCanvas(OverlayBuilder& builder, const std::vector<CanvasItem>& items, float pixelsPerUnit, FontBank& bank,
                     const std::function<GlyphSheet(const OverlayFont&)>& sheetOf)
    {
        const GlyphSheet solid = sheetOf(bank.font(FontFace::builtIn(), canvasPixelHeight(solidFontPoints, pixelsPerUnit)));
        for (const CanvasItem& item : items) {
            const OverlayColor color = overlayColorOf(item.color);
            if (item.kind == CanvasItem::Kind::Rect) {
                if (solid.font == nullptr) continue; // the atlas could not hold a font to draw rectangles with
                // The edges are put on whole pixels, so a rectangle is sharp wherever it is.
                const float left = std::round(item.area.minX() * pixelsPerUnit);
                const float top = std::round(item.area.minY() * pixelsPerUnit);
                const float right = std::round(item.area.maxX() * pixelsPerUnit);
                const float bottom = std::round(item.area.maxY() * pixelsPerUnit);
                if (right > left && bottom > top) builder.rect(left, top, right - left, bottom - top, color, solid);
                continue;
            }

            const OverlayFont& font = bank.font(item.face, canvasPixelHeight(item.size, pixelsPerUnit));
            const GlyphSheet sheet = sheetOf(font);
            if (sheet.font == nullptr) continue; // the atlas could not hold this font
            float lineTop = item.position.y * pixelsPerUnit;
            for (const std::string_view line : splitLines(item.text)) {
                float left = item.position.x * pixelsPerUnit;
                if (item.align == TextAlign::Center) left -= font.textWidth(line) * 0.5f;
                if (item.align == TextAlign::Right) left -= font.textWidth(line);
                builder.text(left, lineTop, sheet, line, color);
                lineTop += font.lineHeight();
            }
        }
    }

} // Lens::Internal

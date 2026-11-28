#pragma once

#include <functional>
#include <vector>
#include "engine/canvas/CanvasImpl.hpp"
#include "engine/fonts/FontBank.hpp"
#include "engine/overlay/OverlayContent.hpp"

namespace Lens::Internal {

    // The height in pixels the font of a piece of text is baked at: the size in screen units times the pixels in a unit, brought into what can be baked.
    [[nodiscard]] int canvasPixelHeight(float size, float pixelsPerUnit);

    // The words of a text, one for each line (a new line is "\n"); a text without lines has one empty line.
    [[nodiscard]] std::vector<std::string_view> splitLines(std::string_view text);

    // The same, without making a list: calls `each(line)` for every line, in order. The canvas lays text out every frame, and a list for each text was an allocation each.
    template<typename Each>
    void forEachLine(std::string_view text, Each&& each)
    {
        size_t start = 0;
        for (;;) {
            const size_t end = text.find('\n', start);
            if (end == std::string_view::npos) {
                each(text.substr(start));
                return;
            }
            each(text.substr(start, end - start));
            start = end + 1;
        }
    }

    // How big a text is, in pixels: the widest line, and the lines together.
    struct TextExtent {
        float width{0.0f};
        float height{0.0f};
    };
    [[nodiscard]] TextExtent textExtent(const OverlayFont& font, std::string_view text);

    // The fonts the canvas needs for what it has: one for each text, and one for the rectangles (their picture is a solid block inside any font). The
    // renderer makes sure the atlas has them before the canvas is laid out.
    [[nodiscard]] std::vector<const OverlayFont*> canvasFonts(const std::vector<CanvasItem>& items, float pixelsPerUnit, FontBank& bank);
    // The same, appended to `fonts` (which is not emptied first, and which keeps its room from one frame to the next when the caller keeps it) without repeating a font that is already in it.
    void addCanvasFonts(const std::vector<CanvasItem>& items, float pixelsPerUnit, FontBank& bank, std::vector<const OverlayFont*>& fonts);

    // Lays the canvas out as the rectangles of the overlay builder, in pixels (screen units times `pixelsPerUnit`). `sheetOf` says where a font is in the
    // atlas. Everything drawn first is under what is drawn later.
    void buildCanvas(OverlayBuilder& builder, const std::vector<CanvasItem>& items, float pixelsPerUnit, FontBank& bank,
                     const std::function<GlyphSheet(const OverlayFont&)>& sheetOf);

    [[nodiscard]] OverlayColor overlayColorOf(const Color& color);

} // Lens::Internal

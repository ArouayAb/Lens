#pragma once

#include <lens/canvas/Canvas.hpp>
#include <lens/core/Immovable.hpp>
#include <memory>
#include <string>
#include <vector>
#include "engine/assets/AssetsImpl.hpp"
#include "engine/fonts/FontFace.hpp"
#include "util/threading/ThreadGuard.hpp"

namespace Lens::Internal {

    // One thing the game drew on the canvas this frame: a rectangle, or a piece of text with the font it was written in (kept alive here, so a font released
    // after the call still draws this frame).
    struct CanvasItem {
        enum class Kind { Rect, Text };
        Kind kind{Kind::Rect};
        Rect area;                        // a rectangle: where and how big, in screen units
        Vec2 position;                    // text: the anchor, in screen units
        std::string text;
        Color color;
        std::shared_ptr<const FontFace> face;
        float size{16.0f};                // text: the height of a line, in screen units
        TextAlign align{TextAlign::Left};
    };

    // The canvas of a game: collects what is drawn during a frame. The renderer draws it (see buildCanvas) and the engine clears it after the frame.
    class CanvasImpl final : public Canvas, Immovable {
    public:
        // More things than this in a frame are dropped (counted, not drawn).
        static constexpr size_t maxItems = 4096;

        explicit CanvasImpl(const AssetsImpl& assets) : assets_(assets) {}

        // What the canvas is drawn on: the size in screen units and how many pixels one unit is (2 on a Retina screen). The engine sets it at every
        // frame, from the window.
        void setScreen(const Size& size, float pixelsPerUnit);
        [[nodiscard]] float pixelsPerUnit() const noexcept { return pixelsPerUnit_; }

        void clear()
        {
            items_.clear();
            dropped_ = 0;
        }
        [[nodiscard]] const std::vector<CanvasItem>& items() const noexcept { return items_; }
        [[nodiscard]] size_t droppedItems() const noexcept { return dropped_; }

        // --- Canvas interface ---------------------------------------------------------------------------------
        Size size() const override { return size_; }
        void rect(const Rect& area, const Color& color) override;
        void text(const Vec2& position, const char* text, const TextStyle& style) override;
        Size measure(const char* text, const TextStyle& style) const override;
        using Canvas::measure;
        using Canvas::text;

    private:
        ThreadGuard thread_; // every call comes from the thread that made the canvas
        const AssetsImpl& assets_;
        Size size_{1280.0f, 720.0f};
        float pixelsPerUnit_{1.0f};
        std::vector<CanvasItem> items_;
        size_t dropped_{0};
    };

} // Lens::Internal

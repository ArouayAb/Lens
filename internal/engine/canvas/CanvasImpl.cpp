#include "engine/canvas/CanvasImpl.hpp"
#include "engine/canvas/CanvasLayout.hpp"

#include <cmath>
#include <string_view>

namespace Lens::Internal {

    void CanvasImpl::setScreen(const Size& size, float pixelsPerUnit)
    {
        size_ = size;
        pixelsPerUnit_ = std::isfinite(pixelsPerUnit) && pixelsPerUnit > 0.0f ? pixelsPerUnit : 1.0f;
    }

    void CanvasImpl::rect(const Rect& area, const Color& color)
    {
        thread_.check("Canvas::rect");
        if (!std::isfinite(area.position.x) || !std::isfinite(area.position.y) || !std::isfinite(area.size.width) || !std::isfinite(area.size.height)) return;
        if (area.size.width <= 0.0f || area.size.height <= 0.0f || color.a <= 0.0f) return; // nothing to see
        if (items_.size() >= maxItems) {
            ++dropped_;
            return;
        }
        CanvasItem item;
        item.kind = CanvasItem::Kind::Rect;
        item.area = area;
        item.color = color;
        items_.push_back(std::move(item));
    }

    void CanvasImpl::text(const Vec2& position, const char* text, const TextStyle& style)
    {
        thread_.check("Canvas::text");
        if (text == nullptr || *text == '\0') return;
        if (!std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(style.size) || style.size <= 0.0f || style.color.a <= 0.0f) return;
        if (items_.size() >= maxItems) {
            ++dropped_;
            return;
        }
        CanvasItem item;
        item.kind = CanvasItem::Kind::Text;
        item.position = position;
        item.text = text;
        item.color = style.color;
        item.face = assets_.fontOrDefault(style.font);
        item.size = style.size;
        item.align = style.align;
        items_.push_back(std::move(item));
    }

    Size CanvasImpl::measure(const char* text, const TextStyle& style) const
    {
        if (text == nullptr || *text == '\0' || !std::isfinite(style.size) || style.size <= 0.0f) return {};
        // The text is measured in the pixels it will be drawn in (letters are baked at whole pixel sizes) and brought back into screen units.
        const OverlayFont& font = assets_.fontBank().font(assets_.fontOrDefault(style.font), canvasPixelHeight(style.size, pixelsPerUnit_));
        const TextExtent extent = textExtent(font, text);
        return {extent.width / pixelsPerUnit_, extent.height / pixelsPerUnit_};
    }

} // Lens::Internal

#pragma once

#include <algorithm>
#include <lens/core/Vec2.hpp>

namespace Lens {

    // A width and a height. Not a Vec2 on purpose: a size is not a position or a direction, and
    // you cannot add a position to it by mistake. `Size` is float, `SizeI` is integer (pixels).
    template<typename T>
    struct BasicSize {
        T width{};
        T height{};

        constexpr BasicSize() = default;
        constexpr BasicSize(T w, T h) : width(w), height(h) {}

        [[nodiscard]] constexpr bool isEmpty() const { return width <= T{0} || height <= T{0}; }
        [[nodiscard]] constexpr T area() const { return width * height; }
        [[nodiscard]] constexpr T aspectRatio() const { return width / height; }
        [[nodiscard]] constexpr BasicVec2<T> toVec2() const { return {width, height}; }

        friend constexpr bool operator==(const BasicSize&, const BasicSize&) = default;
    };

    using Size = BasicSize<float>;
    using SizeI = BasicSize<int>;

    // An axis-aligned rectangle: a position (its minimum corner) and a size.
    //
    // It is "half-open": the minimum edges belong to the rectangle and the maximum edges do not, so two
    // rectangles that only share an edge do not overlap, and a pixel rectangle of width 10 holds exactly 10 pixels.
    // The names minX/maxX/minY/maxY say nothing about which way Y points, so they work for screen
    // coordinates (Y down) as well as for a world with Y up.
    template<typename T>
    struct BasicRect {
        BasicVec2<T> position{};
        BasicSize<T> size{};

        constexpr BasicRect() = default;
        constexpr BasicRect(BasicVec2<T> position_, BasicSize<T> size_) : position(position_), size(size_) {}
        constexpr BasicRect(T x, T y, T width, T height) : position{x, y}, size{width, height} {}

        [[nodiscard]] static constexpr BasicRect fromCorners(BasicVec2<T> low, BasicVec2<T> high)
        {
            return {low, {high.x - low.x, high.y - low.y}};
        }

        [[nodiscard]] constexpr T minX() const { return position.x; }
        [[nodiscard]] constexpr T minY() const { return position.y; }
        [[nodiscard]] constexpr T maxX() const { return position.x + size.width; }
        [[nodiscard]] constexpr T maxY() const { return position.y + size.height; }
        [[nodiscard]] constexpr BasicVec2<T> min() const { return position; }
        [[nodiscard]] constexpr BasicVec2<T> max() const { return {maxX(), maxY()}; }
        [[nodiscard]] constexpr BasicVec2<T> center() const { return {position.x + size.width / T{2}, position.y + size.height / T{2}}; }
        [[nodiscard]] constexpr bool isEmpty() const { return size.isEmpty(); }

        [[nodiscard]] constexpr bool contains(BasicVec2<T> point) const
        {
            return point.x >= minX() && point.x < maxX() && point.y >= minY() && point.y < maxY();
        }

        // True if `other` lies completely inside this rectangle.
        [[nodiscard]] constexpr bool contains(const BasicRect& other) const
        {
            return !other.isEmpty() && other.minX() >= minX() && other.maxX() <= maxX() &&
                   other.minY() >= minY() && other.maxY() <= maxY();
        }

        // True if the rectangles share at least some area. Empty rectangles overlap nothing.
        [[nodiscard]] constexpr bool intersects(const BasicRect& other) const
        {
            return !isEmpty() && !other.isEmpty() && minX() < other.maxX() && other.minX() < maxX() &&
                   minY() < other.maxY() && other.minY() < maxY();
        }

        // The shared area; an empty rectangle if there is none.
        [[nodiscard]] constexpr BasicRect intersection(const BasicRect& other) const
        {
            if (!intersects(other)) {
                return {};
            }
            return fromCorners({std::max(minX(), other.minX()), std::max(minY(), other.minY())},
                               {std::min(maxX(), other.maxX()), std::min(maxY(), other.maxY())});
        }

        // The smallest rectangle that holds both. An empty rectangle contributes nothing.
        [[nodiscard]] constexpr BasicRect united(const BasicRect& other) const
        {
            if (isEmpty()) return other;
            if (other.isEmpty()) return *this;
            return fromCorners({std::min(minX(), other.minX()), std::min(minY(), other.minY())},
                               {std::max(maxX(), other.maxX()), std::max(maxY(), other.maxY())});
        }

        // Grown by `amount` on every side (shrunk if negative).
        [[nodiscard]] constexpr BasicRect expandedBy(T amount) const
        {
            return {{position.x - amount, position.y - amount}, {size.width + amount * T{2}, size.height + amount * T{2}}};
        }

        [[nodiscard]] constexpr BasicRect translated(BasicVec2<T> offset) const { return {position + offset, size}; }

        friend constexpr bool operator==(const BasicRect&, const BasicRect&) = default;
    };

    using Rect = BasicRect<float>;
    using RectI = BasicRect<int>;

} // Lens

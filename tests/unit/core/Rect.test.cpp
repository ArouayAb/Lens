// Tests of the Rect type of lens/core (header only).
#include <doctest/doctest.h>

#include <lens/core/Math.hpp>
#include <lens/core/Rect.hpp>

using namespace Lens;

TEST_CASE("Size")
{
    CHECK(Size{4, 2}.area() == 8.0f);
    CHECK(Size{4, 2}.aspectRatio() == 2.0f);
    CHECK(Size{0, 5}.isEmpty());
    CHECK_FALSE(Size{1, 1}.isEmpty());
    CHECK(SizeI{1920, 1080}.toVec2() == Vec2i{1920, 1080});
}

TEST_CASE("Rect edges and corners")
{
    const Rect r{10, 20, 30, 40};
    CHECK(r.minX() == 10.0f);
    CHECK(r.maxX() == 40.0f);
    CHECK(r.minY() == 20.0f);
    CHECK(r.maxY() == 60.0f);
    CHECK(r.min() == Vec2{10, 20});
    CHECK(r.max() == Vec2{40, 60});
    CHECK(r.center() == Vec2{25, 40});
    CHECK(Rect::fromCorners({1, 2}, {4, 8}) == Rect{1, 2, 3, 6});
    CHECK(RectI{0, 0, 5, 5}.center() == Vec2i{2, 2});
}

TEST_CASE("Rect is half-open: the minimum edge is inside, the maximum edge is outside")
{
    const RectI r{0, 0, 10, 10}; // exactly the pixels 0..9
    CHECK(r.contains(Vec2i{0, 0}));
    CHECK(r.contains(Vec2i{9, 9}));
    CHECK_FALSE(r.contains(Vec2i{10, 5}));
    CHECK_FALSE(r.contains(Vec2i{5, 10}));
    CHECK_FALSE(r.contains(Vec2i{-1, 5}));

    CHECK(r.contains(RectI{2, 2, 3, 3}));
    CHECK(r.contains(r));
    CHECK_FALSE(r.contains(RectI{5, 5, 6, 6}));       // sticks out
    CHECK_FALSE(r.contains(RectI{2, 2, 0, 3}));       // an empty rectangle is not "inside"
}

TEST_CASE("Rect intersection and union")
{
    const Rect a{0, 0, 10, 10};
    const Rect b{5, 5, 10, 10};
    CHECK(a.intersects(b));
    CHECK(a.intersection(b) == Rect{5, 5, 5, 5});
    CHECK(a.united(b) == Rect{0, 0, 15, 15});

    const Rect touching{10, 0, 5, 5}; // shares only the edge x = 10
    CHECK_FALSE(a.intersects(touching));
    CHECK(a.intersection(touching).isEmpty());

    const Rect apart{50, 50, 1, 1};
    CHECK_FALSE(a.intersects(apart));
    CHECK(a.intersection(apart) == Rect{});

    const Rect empty{3, 3, 0, 0};
    CHECK_FALSE(a.intersects(empty));
    CHECK(a.united(empty) == a);                       // an empty rectangle adds nothing
    CHECK(empty.united(a) == a);

    CHECK(a.expandedBy(2) == Rect{-2, -2, 14, 14});
    CHECK(a.expandedBy(-2) == Rect{2, 2, 6, 6});
    CHECK(a.translated({3, 4}) == Rect{3, 4, 10, 10});
}

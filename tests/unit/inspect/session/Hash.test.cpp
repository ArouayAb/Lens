// Tests of the hash: the same input in the same order always gives the same value, any change or reordering gives another, and floats are compared by what they mean.
#include <doctest/doctest.h>

#include <cmath>
#include <limits>
#include "inspect/session/Hash.hpp"

using namespace Lens::Internal::Inspect;

TEST_CASE("an empty hash is the FNV offset, and the same input gives the same value every time")
{
    CHECK(Hasher().value() == 14695981039346656037ull);
    auto make = [] {
        Hasher hash;
        hash.u64(42);
        hash.text("floor");
        hash.f32(1.5f);
        return hash.value();
    };
    CHECK(make() == make());
    CHECK(make() != Hasher().value());
}

TEST_CASE("bytes follow the published FNV-1a values")
{
    Hasher a;
    a.bytes("a", 1);
    CHECK(a.value() == 0xaf63dc4c8601ec8cull);
    Hasher foobar;
    foobar.bytes("foobar", 6);
    CHECK(foobar.value() == 0x85944171f73967e8ull);
}

TEST_CASE("another value, or the same values in another order, gives another hash")
{
    auto two = [](uint64_t first, uint64_t second) {
        Hasher hash;
        hash.u64(first);
        hash.u64(second);
        return hash.value();
    };
    CHECK(two(1, 2) != two(1, 3));
    CHECK(two(1, 2) != two(2, 1));
}

TEST_CASE("texts are separated by their length, so 'ab' then 'c' differs from 'a' then 'bc'")
{
    Hasher x;
    x.text("ab");
    x.text("c");
    Hasher y;
    y.text("a");
    y.text("bc");
    CHECK(x.value() != y.value());
}

TEST_CASE("floats are hashed by what they mean: -0 is 0, every NaN is one, and a different number differs")
{
    auto of = [](float value) {
        Hasher hash;
        hash.f32(value);
        return hash.value();
    };
    CHECK(of(0.0f) == of(-0.0f));
    CHECK(of(std::numeric_limits<float>::quiet_NaN()) == of(-std::numeric_limits<float>::quiet_NaN()));
    CHECK(of(std::nanf("1")) == of(std::numeric_limits<float>::infinity() - std::numeric_limits<float>::infinity()));
    CHECK(of(1.0f) != of(1.0000001f));
    CHECK(of(1.0f) != of(-1.0f));
    CHECK(of(std::numeric_limits<float>::infinity()) != of(-std::numeric_limits<float>::infinity()));
}

// Tests of GroupIndex: numbering the distinct pairs of keys of a frame, again and again, without allocating.
#include <doctest/doctest.h>

#include <map>
#include <utility>
#include "engine/scene/GroupIndex.hpp"
#include "util/diagnostics/AllocationCounter.hpp"

using namespace Lens::Internal;

TEST_CASE("the first pair is group 0, the next new one 1, and a pair seen again keeps its number")
{
    GroupIndex index;
    bool isNew = false;
    CHECK(index.groupOf(10, 20, isNew) == 0);
    CHECK(isNew);
    CHECK(index.groupOf(11, 20, isNew) == 1);
    CHECK(isNew);
    CHECK(index.groupOf(10, 20, isNew) == 0);
    CHECK_FALSE(isNew);
    CHECK(index.groupOf(10, 21, isNew) == 2); // the second key counts too
    CHECK(isNew);
    CHECK(index.groupOf(11, 20, isNew) == 1);
    CHECK_FALSE(isNew);
    CHECK(index.count() == 3);
}

TEST_CASE("clearing forgets everything, and the numbers start again from 0")
{
    GroupIndex index;
    bool isNew = false;
    static_cast<void>(index.groupOf(1, 1, isNew));
    static_cast<void>(index.groupOf(2, 2, isNew));
    index.clear();
    CHECK(index.count() == 0);
    CHECK(index.groupOf(2, 2, isNew) == 0); // the pair that was group 1 is new again
    CHECK(isNew);
    CHECK(index.groupOf(1, 1, isNew) == 1);
}

TEST_CASE("many pairs, more than the table starts with, are all told apart and keep their numbers as it grows")
{
    GroupIndex index;
    bool isNew = false;
    std::map<std::pair<uint64_t, uint64_t>, uint32_t> expected;
    for (uint64_t i = 0; i < 5000; ++i) {
        const std::pair<uint64_t, uint64_t> key{i * 7919u, i % 13u};
        expected[key] = index.groupOf(key.first, key.second, isNew);
        CHECK(isNew);
    }
    CHECK(index.count() == 5000);
    for (const auto& [key, group] : expected) {
        CHECK(index.groupOf(key.first, key.second, isNew) == group);
        CHECK_FALSE(isNew);
    }
    for (uint32_t group = 0; group < 5000; ++group) CHECK(group == expected[{group * 7919u, group % 13u}]); // numbered in the order they came
}

TEST_CASE("keys that are the same in one half and different in the other are different pairs, and so are swapped keys")
{
    GroupIndex index;
    bool isNew = false;
    const uint32_t ab = index.groupOf(5, 9, isNew);
    const uint32_t ba = index.groupOf(9, 5, isNew);
    CHECK(ab != ba);
    CHECK(index.groupOf(5, 0, isNew) != index.groupOf(0, 5, isNew));
}

TEST_CASE("a table that has grown is cleared and used again for a pass of the same size without being made again")
{
    GroupIndex index;
    bool isNew = false;
    for (int frame = 0; frame < 3; ++frame) {
        index.clear();
        for (uint64_t i = 0; i < 1000; ++i) static_cast<void>(index.groupOf(i, i * 3, isNew));
        CHECK(index.count() == 1000);
    }
#if LENS_COUNT_ALLOCATIONS
    const AllocationTotals before = allocationTotals();
    index.clear();
    for (uint64_t i = 0; i < 1000; ++i) static_cast<void>(index.groupOf(i, i * 3, isNew));
    const AllocationTotals after = allocationTotals();
    CHECK(after.allocations == before.allocations);
#endif
}

TEST_CASE("clearing many times, more than a small number, never lets an old pair come back")
{
    GroupIndex index;
    bool isNew = false;
    for (int frame = 0; frame < 20000; ++frame) {
        index.clear();
        CHECK(index.groupOf(77, 88, isNew) == 0);
        CHECK(isNew); // a new frame: the pair of the frame before is not remembered
    }
}

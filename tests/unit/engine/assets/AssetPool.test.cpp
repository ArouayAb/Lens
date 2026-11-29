// Tests of AssetPool.hpp: where the assets of one kind live, how a handle stays safe after its asset is released, and how loads share an asset.
#include <doctest/doctest.h>

#include <memory>
#include <string>
#include "engine/assets/AssetPool.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    struct ThingTag;
    struct Thing {
        explicit Thing(int initial) : value(initial) {}
        int value;
    };
    using Pool = AssetPool<ThingTag, Thing>;

    std::unique_ptr<Thing> make(int value) { return std::make_unique<Thing>(value); }

} // namespace

TEST_CASE("an asset that is added is found by its handle")
{
    Pool pool;
    const auto handle = pool.add(make(7), "", "");
    REQUIRE(pool.find(handle) != nullptr);
    CHECK(pool.find(handle)->value == 7);
    CHECK(pool.size() == 1);
}

TEST_CASE("a handle that was never made, or is from nowhere, finds nothing")
{
    Pool pool;
    pool.add(make(1), "", "");
    CHECK(pool.find(Pool::Handle{}) == nullptr);
    CHECK(pool.find(Pool::Handle{0, 0}) == nullptr);   // the right slot, but not a generation a pool gives
    CHECK(pool.find(Pool::Handle{99, 1}) == nullptr);  // no such slot
}

TEST_CASE("the last release takes the asset out of the pool and hands it back")
{
    Pool pool;
    const auto handle = pool.add(make(5), "", "");

    auto released = pool.release(handle);
    CHECK(released.found);
    REQUIRE(released.last != nullptr);
    CHECK(released.last->value == 5);
    CHECK(pool.find(handle) == nullptr);
    CHECK(pool.size() == 0);
}

TEST_CASE("a released handle does not find the asset that takes its slot")
{
    Pool pool;
    const auto first = pool.add(make(1), "", "");
    static_cast<void>(pool.release(first));

    const auto second = pool.add(make(2), "", ""); // the slot is used again
    CHECK(second.index == first.index);
    CHECK(second.generation != first.generation);
    CHECK(pool.find(first) == nullptr);
    REQUIRE(pool.find(second) != nullptr);
    CHECK(pool.find(second)->value == 2);
}

TEST_CASE("releasing twice, or a handle that finds nothing, reports it")
{
    Pool pool;
    const auto handle = pool.add(make(1), "", "");
    CHECK(pool.release(handle).found);
    CHECK_FALSE(pool.release(handle).found);
    CHECK_FALSE(pool.release(Pool::Handle{}).found);
}

TEST_CASE("every reference needs its release before the asset goes")
{
    Pool pool;
    const auto handle = pool.add(make(3), "", "");
    CHECK(pool.retain(handle));

    auto first = pool.release(handle);
    CHECK(first.found);
    CHECK(first.last == nullptr);          // one reference is left
    CHECK(pool.find(handle) != nullptr);

    auto second = pool.release(handle);
    CHECK(second.last != nullptr);
    CHECK(pool.find(handle) == nullptr);
    CHECK_FALSE(pool.retain(handle));      // too late
}

TEST_CASE("assets are found by name and by key, until they are released")
{
    Pool pool;
    const auto handle = pool.add(make(1), "lamp", "file.png|srgb");

    CHECK(pool.byName("lamp") == handle);
    CHECK(pool.byKey("file.png|srgb") == handle);
    CHECK_FALSE(pool.byName("other").valid());
    CHECK_FALSE(pool.byKey("other").valid());

    static_cast<void>(pool.release(handle));
    CHECK_FALSE(pool.byName("lamp").valid());
    CHECK_FALSE(pool.byKey("file.png|srgb").valid());
}

TEST_CASE("the name of a released asset can be used again")
{
    Pool pool;
    const auto first = pool.add(make(1), "lamp", "");
    static_cast<void>(pool.release(first));
    const auto second = pool.add(make(2), "lamp", "");
    CHECK(pool.byName("lamp") == second);
    CHECK(pool.find(first) == nullptr);
}

TEST_CASE("an asset's name is found from its handle, the names are listed sorted, and a released asset has none")
{
    Pool pool;
    const auto zebra = pool.add(make(1), "zebra", "");
    pool.add(make(2), "apple", "");
    const auto anonymous = pool.add(make(3), "", "");
    CHECK(pool.nameOf(zebra) == "zebra");
    CHECK(pool.nameOf(anonymous).empty());
    CHECK(pool.names() == std::vector<std::string>{"apple", "zebra"}); // the one with no name is not listed
    CHECK(pool.nameOf(Pool::Handle{}).empty());
    pool.release(zebra);
    CHECK(pool.nameOf(zebra).empty());
    CHECK(pool.names() == std::vector<std::string>{"apple"});
}

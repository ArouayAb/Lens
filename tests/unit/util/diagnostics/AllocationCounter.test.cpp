// Tests of AllocationCounter: what is counted in a build that counts allocations (the `profile` preset), and that a build that does not has nothing to count.
#include <doctest/doctest.h>

#include <cstdint>
#include <new>
#include <thread>
#include <vector>
#include "util/diagnostics/AllocationCounter.hpp"

using namespace Lens::Internal;

namespace {

    // Something the compiler cannot see through, so that it does not take away an allocation whose result is never used.
    void* volatile sink = nullptr;

    struct alignas(64) Wide {
        char bytes[64];
    };

} // namespace

#if LENS_COUNT_ALLOCATIONS

TEST_CASE("a build that counts says so, and counts every kind of new and what it asked for")
{
    CHECK(allocationsAreCounted());

    const AllocationTotals start = allocationTotals();
    char* one = new char[1000];
    sink = one;
    const AllocationTotals afterArray = allocationTotals();
    int* two = new int(7);
    sink = two;
    const AllocationTotals afterSingle = allocationTotals();
    Wide* wide = new Wide;
    sink = wide;
    const AllocationTotals afterAligned = allocationTotals();
    delete[] one;
    delete two;
    delete wide;
    const AllocationTotals afterDeletes = allocationTotals();

    CHECK(afterArray.allocations == start.allocations + 1);
    CHECK(afterArray.bytes == start.bytes + 1000);
    CHECK(afterSingle.allocations == afterArray.allocations + 1);
    CHECK(afterSingle.bytes == afterArray.bytes + sizeof(int));
    CHECK(afterAligned.allocations == afterSingle.allocations + 1);
    CHECK(afterAligned.bytes == afterSingle.bytes + sizeof(Wide));
    CHECK(reinterpret_cast<std::uintptr_t>(wide) % 64 == 0); // the alignment that was asked for is the alignment that was given
    CHECK(afterDeletes.allocations == afterAligned.allocations); // freeing is not allocating
    CHECK(afterDeletes.bytes == afterAligned.bytes);
}

TEST_CASE("containers allocate through the counting operators, and growing one counts each time it makes room")
{
    const AllocationTotals start = allocationTotals();
    std::vector<int> numbers;
    for (int i = 0; i < 100; ++i) numbers.push_back(i);
    sink = numbers.data();
    const AllocationTotals end = allocationTotals();
    CHECK(end.allocations - start.allocations >= 5); // growing by doubling: 1, 2, 4, 8, ... 128 elements
    CHECK(end.allocations - start.allocations <= 20);

    const AllocationTotals before = allocationTotals();
    std::vector<int> reserved;
    reserved.reserve(100);
    for (int i = 0; i < 100; ++i) reserved.push_back(i);
    sink = reserved.data();
    const AllocationTotals after = allocationTotals();
    CHECK(after.allocations - before.allocations == 1); // room made once: the reason to reserve
    CHECK(after.bytes - before.bytes == 100 * sizeof(int));
}

TEST_CASE("an allocation can be noted by hand, as the physics library's allocator does")
{
    const AllocationTotals start = allocationTotals();
    noteAllocation(42);
    const AllocationTotals end = allocationTotals();
    CHECK(end.allocations == start.allocations + 1);
    CHECK(end.bytes == start.bytes + 42);
}

TEST_CASE("allocations from several threads are all counted")
{
    constexpr int threads = 4;
    constexpr int perThread = 2000;
    const AllocationTotals start = allocationTotals();
    std::vector<std::thread> workers;
    for (int t = 0; t < threads; ++t) {
        workers.emplace_back([] {
            for (int i = 0; i < perThread; ++i) {
                char* block = new char[16];
                sink = block;
                delete[] block;
            }
        });
    }
    for (std::thread& worker : workers) worker.join();
    const AllocationTotals end = allocationTotals();
    CHECK(end.allocations - start.allocations >= static_cast<uint64_t>(threads) * perThread); // the threads themselves allocate a little more
    CHECK(end.bytes - start.bytes >= static_cast<uint64_t>(threads) * perThread * 16);
}

TEST_CASE("a size of zero still gives an address, and counts")
{
    const AllocationTotals start = allocationTotals();
    void* nothing = ::operator new(0);
    sink = nothing;
    const AllocationTotals end = allocationTotals();
    CHECK(nothing != nullptr);
    CHECK(end.allocations == start.allocations + 1);
    CHECK(end.bytes == start.bytes);
    ::operator delete(nothing);
}

#else

TEST_CASE("a build that does not count says so, counts nothing, and noting an allocation does nothing")
{
    CHECK_FALSE(allocationsAreCounted());
    const AllocationTotals start = allocationTotals();
    char* block = new char[1000];
    sink = block;
    noteAllocation(42);
    const AllocationTotals end = allocationTotals();
    delete[] block;
    CHECK(start.allocations == 0);
    CHECK(start.bytes == 0);
    CHECK(end.allocations == 0);
    CHECK(end.bytes == 0);
}

#endif

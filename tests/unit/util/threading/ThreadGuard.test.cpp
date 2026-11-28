// Tests of ThreadGuard.hpp: the engine is used from the thread that made it. (A call from another thread ends the program, so only the question
// "is this the owner?" is tested from another thread.)
#include <doctest/doctest.h>

#include <thread>
#include "util/threading/ThreadGuard.hpp"

using namespace Lens::Internal;

TEST_CASE("the thread that made a guard owns it, and no other thread does")
{
    const ThreadGuard guard;
    CHECK(guard.isOwner());

    bool otherThreadOwns = true;
    std::thread other([&] { otherThreadOwns = guard.isOwner(); });
    other.join();
    CHECK_FALSE(otherThreadOwns);
}

TEST_CASE("a check from the owning thread does nothing")
{
    const ThreadGuard guard;
    guard.check("a call");
    CHECK(guard.isOwner());
}

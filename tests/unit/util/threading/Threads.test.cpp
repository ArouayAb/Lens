// Tests of Threads: how many threads the machine has, and how many a setting asks for.
#include <doctest/doctest.h>

#include <algorithm>
#include <thread>
#include "util/threading/Threads.hpp"

#if defined(__APPLE__)
#include <sys/sysctl.h>
#endif

using namespace Lens::Internal;

TEST_CASE("the machine has at least one thread, and as many as the standard library says")
{
    CHECK(hardwareThreads() >= 1);
    if (std::thread::hardware_concurrency() > 0) CHECK(hardwareThreads() == static_cast<int>(std::thread::hardware_concurrency()));
}

TEST_CASE("the default is at least one thread and no more than the machine has")
{
    CHECK(defaultThreads() >= 1);
    CHECK(defaultThreads() <= hardwareThreads());
#if defined(__APPLE__)
    int fastCores = 0;
    size_t size = sizeof(fastCores);
    if (sysctlbyname("hw.perflevel0.physicalcpu", &fastCores, &size, nullptr, 0) == 0 && fastCores >= 1) CHECK(defaultThreads() == std::min(fastCores, hardwareThreads())); // the fast cores
#endif
}

TEST_CASE("0 asks for the default, and a number asks for that many")
{
    const int machine = hardwareThreads();
    CHECK(resolveThreads(0) == defaultThreads());
    CHECK(resolveThreads(1) == 1); // the engine's thread alone
    if (machine >= 2) CHECK(resolveThreads(2) == 2);
    if (machine >= 4) CHECK(resolveThreads(4) == 4);
}

TEST_CASE("a machine is not given more threads than it has, and a number that makes no sense is the default")
{
    const int machine = hardwareThreads();
    CHECK(resolveThreads(machine + 100) == machine);
    CHECK(resolveThreads(1000000) == machine);
    CHECK(resolveThreads(-5) == defaultThreads());
}

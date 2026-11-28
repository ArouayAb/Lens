// Tests of who is the controller: the first to ask, a second refused or made an observer, a place freed by leaving, observers always, and no race between threads.
#include <doctest/doctest.h>

#include <atomic>
#include <thread>
#include <vector>
#include "inspect/transport/RoleArbiter.hpp"

using namespace Lens::Internal::Inspect;

TEST_CASE("observers are always granted, and do not take the controller's place")
{
    RoleArbiter arbiter;
    for (uint64_t id = 1; id <= 50; ++id) {
        const auto grant = arbiter.request(id, Role::Observer, false);
        CHECK(grant.granted);
        CHECK(grant.role == Role::Observer);
    }
    CHECK_FALSE(arbiter.controller().has_value());
}

TEST_CASE("the first to ask is the controller, and asking again keeps it")
{
    RoleArbiter arbiter;
    const auto first = arbiter.request(1, Role::Controller, false);
    CHECK(first.granted);
    CHECK(first.role == Role::Controller);
    CHECK(arbiter.controller() == 1);
    CHECK(arbiter.request(1, Role::Controller, false).granted);
}

TEST_CASE("a second who wants control is refused, or made an observer if it accepts that")
{
    RoleArbiter arbiter;
    CHECK(arbiter.request(1, Role::Controller, false).granted);
    const auto refused = arbiter.request(2, Role::Controller, false);
    CHECK_FALSE(refused.granted);
    const auto downgraded = arbiter.request(3, Role::Controller, true);
    CHECK(downgraded.granted);
    CHECK(downgraded.role == Role::Observer);
    CHECK(arbiter.controller() == 1);
}

TEST_CASE("the controller leaving frees the place at once, and an observer leaving changes nothing")
{
    RoleArbiter arbiter;
    CHECK(arbiter.request(1, Role::Controller, false).granted);
    arbiter.release(2); // not the controller
    CHECK(arbiter.controller() == 1);
    arbiter.release(1);
    CHECK_FALSE(arbiter.controller().has_value());
    CHECK(arbiter.request(2, Role::Controller, false).granted);
}

TEST_CASE("when many connections ask at the same time exactly one is the controller")
{
    for (int round = 0; round < 20; ++round) {
        RoleArbiter arbiter;
        std::atomic<int> granted{0};
        std::vector<std::thread> threads;
        for (uint64_t id = 1; id <= 8; ++id) {
            threads.emplace_back([&, id] {
                if (arbiter.request(id, Role::Controller, false).granted) ++granted;
            });
        }
        for (auto& thread : threads) thread.join();
        CHECK(granted == 1);
    }
}

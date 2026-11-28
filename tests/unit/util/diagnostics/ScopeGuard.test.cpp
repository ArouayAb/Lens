// Tests of ScopeGuard.hpp: cleanup that runs at the end of a scope.
#include <doctest/doctest.h>

#include <stdexcept>
#include <string>

#include "util/diagnostics/ScopeGuard.hpp"

using namespace Lens::Internal;

TEST_CASE("scopeExit runs when the scope ends normally and when an exception leaves it")
{
    int runs = 0;
    {
        const auto guard = scopeExit([&] { ++runs; });
        CHECK(runs == 0); // not before the end
    }
    CHECK(runs == 1);

    CHECK_THROWS_AS(([&] {
                        const auto guard = scopeExit([&] { ++runs; });
                        throw std::runtime_error("failed");
                    })(),
                    std::runtime_error);
    CHECK(runs == 2);
}

TEST_CASE("onFailure runs only when an exception leaves the scope")
{
    int runs = 0;
    {
        const auto guard = onFailure([&] { ++runs; });
    }
    CHECK(runs == 0);

    CHECK_THROWS_AS(([&] {
                        const auto guard = onFailure([&] { ++runs; });
                        throw std::runtime_error("failed");
                    })(),
                    std::runtime_error);
    CHECK(runs == 1);
}

TEST_CASE("a cleanup that throws does not replace the original exception")
{
    CHECK_THROWS_WITH_AS(([&] {
                             const auto guard = onFailure([] { throw std::logic_error("cleanup failed"); });
                             const auto always = scopeExit([] { throw std::logic_error("cleanup failed too"); });
                             throw std::runtime_error("the original");
                         })(),
                         "the original", std::runtime_error);
}

TEST_CASE("a guard made while another exception unwinds does not mistake that exception for its own")
{
    struct MakesGuardWhileUnwinding {
        int* runs;
        ~MakesGuardWhileUnwinding()
        {
            const auto guard = onFailure([this] { ++*runs; });
        }
    };
    int runs = 0;
    CHECK_THROWS_AS(([&] {
                        const MakesGuardWhileUnwinding object{&runs};
                        throw std::runtime_error("failed");
                    })(),
                    std::runtime_error);
    CHECK(runs == 0);
}

TEST_CASE("cleanups run in the opposite order of their guards")
{
    std::string order;
    {
        const auto first = scopeExit([&] { order += "1"; });
        const auto second = scopeExit([&] { order += "2"; });
    }
    CHECK(order == "21");
}

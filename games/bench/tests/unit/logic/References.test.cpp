// Tests of the reference table: known scenes have a positive reference, unknown ones none, and no scene is listed twice.
#include <doctest/doctest.h>

#include <set>
#include "References.hpp"

using namespace Bench;

TEST_CASE("an unknown scene has no reference, and every listed one has a positive one")
{
    CHECK(referenceFor("no such scene") == 0.0);
    CHECK(referenceFor("") == 0.0);
    std::set<std::string> seen;
    for (const std::string& name : calibratedScenes()) {
        INFO(name);
        CHECK(referenceFor(name) > 0.0);
        CHECK(seen.insert(name).second);
    }
}

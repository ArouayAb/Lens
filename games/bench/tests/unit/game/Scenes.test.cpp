// Tests of the list of scenes.
#include <doctest/doctest.h>

#include <set>
#include <string>
#include "BenchScene.hpp"
#include "References.hpp"

using namespace Bench;

TEST_CASE("every scene has a name of its own, a length, a weight and a metric")
{
    const auto scenes = makeScenes();
    REQUIRE_FALSE(scenes.empty());
    std::set<std::string> names;
    for (const auto& scene : scenes) {
        INFO(scene->name());
        CHECK(std::string(scene->name()).size() > 0);
        CHECK(std::string(scene->name()) == std::string(scene->name()).substr(0, std::string(scene->name()).find_first_of(" ,"))); // a name that --scene can take
        CHECK(names.insert(scene->name()).second);
        CHECK(scene->seconds() > 0.0);
        CHECK(scene->weight() > 0.0);
        CHECK(std::string(scene->metric()).size() > 0);
    }
}

TEST_CASE("the first scene is the docks, which measures the frame")
{
    const auto scenes = makeScenes();
    CHECK(std::string(scenes.front()->name()) == "docks");
    CHECK(scenes.front()->timeBase() == TimeBase::Frames);
    CHECK(scenes.front()->measure(8.0, 99.0) == 8.0);
}

TEST_CASE("every scene of the benchmark has a reference, so that a full run gets a score")
{
    for (const auto& scene : makeScenes()) {
        INFO(scene->name());
        CHECK(referenceFor(scene->name()) > 0.0);
    }
}

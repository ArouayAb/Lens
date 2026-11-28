// Tests of BuildPlan: the making of a world as steps.
#include <doctest/doctest.h>

#include "BuildPlan.hpp"

using namespace Bench;

TEST_CASE("a plan with no steps is done, at 1, and has nothing to run")
{
    BuildPlan plan;
    CHECK(plan.count() == 0);
    CHECK(plan.done());
    CHECK(plan.fraction() == 1.0);
    CHECK_FALSE(plan.runNext());
    CHECK(plan.nextLabel().empty());
}

TEST_CASE("steps run one at a time in the order they were added, and the label is that of the one to come")
{
    BuildPlan plan;
    std::string order;
    plan.add("ships", [&] { order += "a"; });
    plan.add("houses", [&] { order += "b"; });
    plan.add("lights", [&] { order += "c"; });
    CHECK(plan.count() == 3);
    CHECK(plan.nextLabel() == "ships");
    CHECK(plan.runNext());
    CHECK(order == "a");
    CHECK(plan.nextLabel() == "houses");
    CHECK(plan.runNext());
    CHECK(plan.runNext());
    CHECK(order == "abc");
    CHECK(plan.done());
    CHECK(plan.nextLabel() == "lights"); // the last one's, when none is left
    CHECK_FALSE(plan.runNext());
    CHECK(order == "abc"); // nothing runs twice
}

TEST_CASE("the fraction is the weight done over the whole, so a big step moves the bar more")
{
    BuildPlan plan;
    plan.add("small", {}, 1.0);
    plan.add("big", {}, 3.0);
    CHECK(plan.fraction() == doctest::Approx(0.0));
    plan.runNext();
    CHECK(plan.fraction() == doctest::Approx(0.25));
    plan.runNext();
    CHECK(plan.fraction() == doctest::Approx(1.0));
}

TEST_CASE("a weight below 0 counts as 0, all-zero weights are done, and a step without work is allowed")
{
    BuildPlan plan;
    plan.add("a", {}, -5.0);
    plan.add("b", {}, 0.0);
    CHECK(plan.fraction() == 1.0);
    CHECK(plan.runNext());
    CHECK(plan.runNext());
    CHECK(plan.done());
}

TEST_CASE("runAll does what is left, and clear empties the plan for the next scene")
{
    BuildPlan plan;
    int count = 0;
    for (int i = 0; i < 5; ++i) plan.add("step", [&] { ++count; });
    plan.runNext();
    plan.runAll();
    CHECK(count == 5);
    CHECK(plan.fraction() == doctest::Approx(1.0));
    plan.clear();
    CHECK(plan.count() == 0);
    CHECK(plan.fraction() == 1.0);
    plan.add("again", [&] { ++count; });
    plan.runAll();
    CHECK(count == 6);
}

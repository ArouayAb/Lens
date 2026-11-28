// Tests of the cargo plan: the size of a block, that crates touch and never overlap, that blocks stay in the yard, and the budget per preset.
#include <doctest/doctest.h>

#include <cmath>
#include "StackPlan.hpp"

using namespace Bench;

TEST_CASE("a block is columns by rows by layers of crates that touch and do not overlap")
{
    StackSpec spec;
    spec.columns = 3;
    spec.rows = 2;
    spec.layers = 4;
    spec.size = 2.0f;
    const std::vector<Crate> crates = stackBlock({10.0f, 1.0f, -20.0f}, spec, 7);
    REQUIRE(crates.size() == 24);
    float lowest = 1e9f, highest = -1e9f;
    for (const Crate& c : crates) {
        CHECK(c.block == 7);
        lowest = std::min(lowest, c.centre.y - 1.0f);
        highest = std::max(highest, c.centre.y + 1.0f);
    }
    CHECK(lowest == doctest::Approx(1.0f));
    CHECK(highest == doctest::Approx(1.0f + 8.0f));
    for (size_t i = 0; i < crates.size(); ++i) {
        for (size_t j = i + 1; j < crates.size(); ++j) {
            const Lens::Vec3 d = crates[i].centre - crates[j].centre;
            CHECK((std::abs(d.x) >= 2.0f - 1e-4f || std::abs(d.y) >= 2.0f - 1e-4f || std::abs(d.z) >= 2.0f - 1e-4f));
        }
    }
}

TEST_CASE("an empty or negative spec makes nothing")
{
    StackSpec spec;
    spec.columns = 0;
    CHECK(stackBlock({}, spec, 0).empty());
    CHECK(planYard(100, 0, 0, 100, -100, 0, spec).crates.empty());
    CHECK(planYard(0, 0, 0, 100, -100, 0, StackSpec{}).crates.empty());
}

TEST_CASE("the yard holds whole blocks, as many as the target needs, inside the rectangle, and no more than fit")
{
    const StackSpec spec; // 960 a block
    const YardPlan plan = planYard(5000, -100.0f, -50.0f, 100.0f, -140.0f, 2.0f, spec);
    CHECK(plan.blocks == 6);
    CHECK(plan.crates.size() == 6 * 960);
    for (const Crate& c : plan.crates) {
        CHECK(c.centre.x > -100.0f);
        CHECK(c.centre.x < 100.0f);
        CHECK(c.centre.z < -50.0f);
        CHECK(c.centre.z > -140.0f);
        CHECK(c.centre.y > 2.0f);
    }
    const YardPlan packed = planYard(1000000, -100.0f, -50.0f, 100.0f, -140.0f, 2.0f, spec);
    CHECK(packed.blocks < 1000000 / 960);
    CHECK(packed.blocks >= 6);
}

TEST_CASE("the budget grows with the preset and stays under what the engine holds")
{
    CHECK(cargoBudget(Preset::Low) < cargoBudget(Preset::Medium));
    CHECK(cargoBudget(Preset::Medium) < cargoBudget(Preset::High));
    CHECK(cargoBudget(Preset::High) < cargoBudget(Preset::Ultra));
    CHECK(cargoBudget(Preset::Ultra) <= 45000);
}

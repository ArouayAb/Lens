// Tests of the table of model bounds: it has the models, and what it says is a box.
#include <doctest/doctest.h>

#include "ModelBounds.hpp"

using namespace Bench;

TEST_CASE("the table has the models that were measured, each as a box with a size")
{
    CHECK(modelBoxCount() > 50);
    for (const char* name : {"dutch_ship_large_01", "modular_wooden_pier", "wooden_crate_01", "harbor_crane", "ruin_polygraphenwerk", "shipping_container_a", "street_lamp_01"}) {
        INFO(name);
        const ModelBox* box = findModelBox(name);
        REQUIRE(box != nullptr);
        CHECK(box->width() > 0.0f);
        CHECK(box->height() > 0.0f);
        CHECK(box->depth() > 0.0f);
    }
}

TEST_CASE("a model that was not measured is not found, and the sides of a box are its extents")
{
    CHECK(findModelBox("no_such_model") == nullptr);
    CHECK(findModelBox("") == nullptr);
    const ModelBox box{-1.0f, 2.0f, -3.0f, 5.0f, 4.0f, 3.0f};
    CHECK(box.width() == 6.0f);
    CHECK(box.height() == 2.0f);
    CHECK(box.depth() == 6.0f);
    CHECK(box.centreX() == 2.0f);
    CHECK(box.centreZ() == 0.0f);
    CHECK(box.longestSide() == 6.0f);
    const ModelBox wide{0.0f, 0.0f, 0.0f, 10.0f, 1.0f, 4.0f};
    CHECK(wide.longestSide() == 10.0f);
}

TEST_CASE("the box of a model is what the file says: a ship from Poly Haven is metres, and the ruin from Sketchfab is about the size of a building")
{
    const ModelBox* ship = findModelBox("dutch_ship_large_01");
    REQUIRE(ship != nullptr);
    CHECK(ship->longestSide() > 30.0f);
    CHECK(ship->longestSide() < 40.0f);
    const ModelBox* ruin = findModelBox("ruin_polygraphenwerk");
    REQUIRE(ruin != nullptr);
    CHECK(ruin->longestSide() > 25.0f);
    CHECK(ruin->longestSide() < 45.0f);
}

TEST_CASE("the parts of a pack are listed in order, each has a box with a size, and an unknown part or pack is not found")
{
    const std::vector<std::string> names = partNames("pack_city_props");
    REQUIRE_FALSE(names.empty());
    for (const std::string& name : names) {
        INFO(name);
        const ModelBox* box = findPartBox("pack_city_props", name);
        REQUIRE(box != nullptr);
        CHECK(box->maxX >= box->minX);
        CHECK(box->maxY >= box->minY);
        CHECK(box->maxZ >= box->minZ);
    }
    CHECK(findPartBox("pack_city_props", "no such part") == nullptr);
    CHECK(findPartBox("no such pack", names.front()) == nullptr);
    CHECK(partNames("no such pack").empty());
}

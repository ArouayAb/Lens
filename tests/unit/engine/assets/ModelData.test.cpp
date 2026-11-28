// Tests of ModelData: what an imported file leaves behind.
#include <doctest/doctest.h>

#include "engine/assets/ModelData.hpp"

using namespace Lens;
using namespace Lens::Internal;

TEST_CASE("a model starts empty, and a part starts with no mesh, no material and no placement")
{
    const ModelData model;
    CHECK(model.name.empty());
    CHECK(model.parts.empty());

    const ModelPartData part;
    CHECK(part.name.empty());
    CHECK_FALSE(part.mesh.valid());
    CHECK_FALSE(part.material.valid());
    CHECK(part.transform[3].w == 1.0f); // the matrix of a part that was never placed still has its homogeneous corner
}

TEST_CASE("a model keeps its parts in the order they were added")
{
    ModelData model;
    model.parts.push_back({"first", MeshHandle{1}, MaterialHandle{2}, {}});
    model.parts.push_back({"second", MeshHandle{3}, MaterialHandle{4}, {}});
    REQUIRE(model.parts.size() == 2);
    CHECK(model.parts[0].name == "first");
    CHECK(model.parts[1].mesh == MeshHandle{3});
}

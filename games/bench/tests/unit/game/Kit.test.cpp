// Tests of the kit: where the assets are, and what happens when they are not.
#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include "BenchSupport.hpp"
#include "Kit.hpp"

using namespace Bench;
using namespace BenchTest;

TEST_CASE("the paths of the assets follow the layout the fetch tools make")
{
    Options options;
    options.assetDirectory = "/data/assets";
    CHECK(modelPath(options, "wooden_crate_01") == "/data/assets/models/wooden_crate_01/wooden_crate_01.gltf");
    CHECK(skyPath(options, "kloppenheim_02") == "/data/assets/hdris/kloppenheim_02_4k.hdr");
    CHECK(texturePath(options, "old_stone_wall", "diff") == "/data/assets/textures/old_stone_wall/old_stone_wall_diff_2k.jpg");
    CHECK(texturePath(options, "old_stone_wall", "normal") == "/data/assets/textures/old_stone_wall/old_stone_wall_normal_2k.jpg");
}

TEST_CASE("a model that is not there is reported once and gives no entity, and the run goes on")
{
    resetMissingAssets();
    auto engine = makeEngine();
    Options options;
    options.assetDirectory = "/nowhere";
    SceneContext context(*engine, options);
    CHECK(place(context, "wooden_crate_01", {}).isNull());
    CHECK(place(context, "wooden_crate_01", {{1.0f, 0.0f, 0.0f}}).isNull());
    CHECK(missingAssetCount() == 1); // the same file is one thing missing
    CHECK(place(context, "barrel_03", {}).isNull());
    CHECK(missingAssetCount() == 2);
    CHECK(context.spawned().empty());
    resetMissingAssets();
    CHECK(missingAssetCount() == 0);
}

TEST_CASE("a material whose pictures are not there is a plain stand-in of the colour given, so a scene still has a ground")
{
    resetMissingAssets();
    auto engine = makeEngine();
    Options options;
    options.assetDirectory = "/nowhere";
    SceneContext context(*engine, options);
    const Lens::MaterialHandle material = pbrMaterial(context, "cobblestone_floor_01", {}, 1.0f, {0.2f, 0.3f, 0.4f, 1.0f});
    CHECK(material.valid());
    CHECK(missingAssetCount() == 1);
    resetMissingAssets();
}

TEST_CASE("something else that is missing can be noted, once")
{
    resetMissingAssets();
    noteMissing("the sky");
    noteMissing("the sky");
    noteMissing("the moon");
    CHECK(missingAssetCount() == 2);
    resetMissingAssets();
}

TEST_CASE("a Sketchfab model is found by its folder, and a Poly Haven one by its name")
{
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "lens_bench_kit_test";
    fs::remove_all(root);
    fs::create_directories(root / "sketchfab" / "harbor_crane");
    fs::create_directories(root / "models" / "wooden_crate_01");
    std::ofstream(root / "sketchfab" / "harbor_crane" / "scene.gltf") << "{}";
    std::ofstream(root / "models" / "wooden_crate_01" / "wooden_crate_01.gltf") << "{}";
    Options options;
    options.assetDirectory = root.string();
    CHECK(fs::path(modelPath(options, "harbor_crane")) == root / "sketchfab" / "harbor_crane" / "scene.gltf");
    CHECK(fs::path(modelPath(options, "wooden_crate_01")) == root / "models" / "wooden_crate_01" / "wooden_crate_01.gltf");
    CHECK(fs::path(modelPath(options, "nothing_here")) == root / "models" / "nothing_here" / "nothing_here.gltf"); // not there: the Poly Haven address
    fs::remove_all(root);
}

TEST_CASE("a model is scaled to the size asked for by the side asked for, and a side with no length leaves it alone")
{
    const ModelBox box{-1.0f, 0.0f, -2.0f, 3.0f, 8.0f, 6.0f}; // 4 wide, 8 high, 8 deep
    CHECK(fitScale(box, FitBy::Width, 2.0f) == doctest::Approx(0.5f));
    CHECK(fitScale(box, FitBy::Height, 4.0f) == doctest::Approx(0.5f));
    CHECK(fitScale(box, FitBy::Depth, 16.0f) == doctest::Approx(2.0f));
    CHECK(fitScale(box, FitBy::LongestSide, 80.0f) == doctest::Approx(10.0f));
    CHECK(fitScale({0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f}, FitBy::Width, 5.0f) == 1.0f);
}

TEST_CASE("a fitted model has the middle of its base on the position, whatever its origin and the way it turns")
{
    // A model whose origin is in a corner: the box runs from (2, 1, 3) to (6, 5, 9) in the file's units.
    const ModelBox box{2.0f, 1.0f, 3.0f, 6.0f, 5.0f, 9.0f};
    for (const float yaw : {0.0f, 90.0f, 37.0f, 180.0f}) {
        Fit fit;
        fit.position = {10.0f, 2.0f, -4.0f};
        fit.size = 12.0f; // the depth, 6 long, doubled
        fit.by = FitBy::Depth;
        fit.yawDegrees = yaw;
        const Lens::Transform t = fitTransform(box, fit);
        CHECK(t.scale.x == doctest::Approx(2.0f));
        // The middle of the base of the box, in the file's units, goes where the position is.
        const Lens::Vec3 base{4.0f, 1.0f, 6.0f};
        const Lens::Vec3 placed = t.position + t.rotation * (base * 2.0f);
        CHECK(placed.x == doctest::Approx(10.0f).epsilon(1.0e-4));
        CHECK(placed.y == doctest::Approx(2.0f).epsilon(1.0e-4));
        CHECK(placed.z == doctest::Approx(-4.0f).epsilon(1.0e-4));
    }
}

TEST_CASE("a model that does not sit on the ground keeps its own height, and a sunk one is lower by the sink")
{
    const ModelBox box{-1.0f, 3.0f, -1.0f, 1.0f, 5.0f, 1.0f};
    Fit fit;
    fit.position = {0.0f, 10.0f, 0.0f};
    fit.size = 2.0f;
    fit.by = FitBy::Width;
    fit.onGround = false;
    CHECK(fitTransform(box, fit).position.y == doctest::Approx(10.0f)); // the file's own height is kept
    fit.onGround = true;
    CHECK(fitTransform(box, fit).position.y == doctest::Approx(7.0f)); // the base (3) is brought to 10
    fit.sink = 1.5f;
    CHECK(fitTransform(box, fit).position.y == doctest::Approx(5.5f));
}

TEST_CASE("a model that is not measured, or not there, is reported and gives no entity")
{
    resetMissingAssets();
    auto engine = makeEngine();
    Options options;
    options.assetDirectory = "/nowhere";
    SceneContext context(*engine, options);
    CHECK(placeFitted(context, "no_such_model", {}).isNull()); // no box
    CHECK(placeFitted(context, "harbor_crane", {}).isNull());  // a box, but no file
    CHECK(missingAssetCount() == 2);
    resetMissingAssets();
}


TEST_CASE("a fit is the four usual things and leaves the rest at their defaults")
{
    const Fit f = fitAt({1.0f, 2.0f, 3.0f}, 5.0f, FitBy::Height, 90.0f);
    CHECK(f.position == Lens::Vec3{1.0f, 2.0f, 3.0f});
    CHECK(f.size == 5.0f);
    CHECK(f.by == FitBy::Height);
    CHECK(f.yawDegrees == 90.0f);
    CHECK(f.tiltDegrees == 0.0f);
    CHECK(f.onGround);
    CHECK(fitAt({}, 1.0f).by == FitBy::LongestSide);
}

TEST_CASE("a mesh is put at its place, turned about the vertical, and kept by the context")
{
    auto engine = makeEngine();
    Options options;
    SceneContext context(*engine, options);
    const Lens::EntityId id = placeMesh(context, "Thing", engine->assets().cube(), engine->assets().createMaterial(Lens::MaterialDesc{}), {4.0f, 5.0f, 6.0f}, 90.0f);
    REQUIRE_FALSE(id.isNull());
    CHECK(engine->scene().transform(id).position == Lens::Vec3{4.0f, 5.0f, 6.0f});
    const Lens::Vec3 along = engine->scene().transform(id).rotation * Lens::Vec3{0.0f, 0.0f, 1.0f};
    CHECK(along.x == doctest::Approx(1.0f).epsilon(1e-4)); // a quarter turn: z becomes x
    REQUIRE(context.spawned().size() == 1);
    CHECK(context.spawned()[0] == id);
}

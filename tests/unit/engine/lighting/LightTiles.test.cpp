// Tests of LightTiles: which lights can reach which part of the picture.
#include <doctest/doctest.h>

#include <cmath>
#include <random>
#include <vector>
#include "engine/frame/CameraMath.hpp"
#include "engine/lighting/LightTiles.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    constexpr float nearPlane = 0.1f;
    constexpr float aspect = 16.0f / 9.0f;

    Camera makeCamera()
    {
        Camera camera;
        camera.position = {0.0f, 0.0f, 0.0f};
        camera.target = {0.0f, 0.0f, -1.0f}; // looks down -z
        camera.fovY = Angle::degrees(60.0f);
        camera.nearPlane = nearPlane;
        camera.farPlane = 100.0f;
        return camera;
    }

    FrameLights lightsAt(std::initializer_list<Vec4> positionRadius)
    {
        FrameLights lights;
        for (const Vec4& value : positionRadius) {
            lights.pointLights[lights.pointLightCount].positionRadius = value;
            lights.pointLights[lights.pointLightCount].colorIntensity = {1.0f, 1.0f, 1.0f, 0.0f};
            ++lights.pointLightCount;
        }
        return lights;
    }

    // The numbers in the list of a tile.
    std::vector<uint32_t> listOf(const LightTileData& tiles, uint32_t tile)
    {
        std::vector<uint32_t> list;
        for (uint32_t slot = 0; slot < lightTileSlots; ++slot) {
            const uint32_t entry = lightTileEntry(tiles, tile, slot);
            if (entry == lightTileEnd) break;
            list.push_back(entry);
        }
        return list;
    }

    bool contains(const std::vector<uint32_t>& list, uint32_t light)
    {
        for (const uint32_t entry : list) if (entry == light) return true;
        return false;
    }

    // The tile a point of the world is seen in, or -1 when it is not in the picture.
    int tileOfWorldPoint(const Vec3& point, const Mat4& view, const Mat4& projection)
    {
        const Vec4 clip = projection * (view * Vec4{point, 1.0f});
        if (!(clip.w > 0.0f)) return -1;
        const float x = clip.x / clip.w;
        const float y = clip.y / clip.w;
        if (x < -1.0f || x > 1.0f || y < -1.0f || y > 1.0f) return -1;
        const auto tx = static_cast<uint32_t>(std::min((x * 0.5f + 0.5f) * static_cast<float>(lightTilesX), static_cast<float>(lightTilesX - 1)));
        const auto ty = static_cast<uint32_t>(std::min((y * 0.5f + 0.5f) * static_cast<float>(lightTilesY), static_cast<float>(lightTilesY - 1)));
        return static_cast<int>(ty * lightTilesX + tx);
    }

} // namespace

TEST_CASE("a frame without lights has empty lists everywhere")
{
    const Camera camera = makeCamera();
    LightTileData tiles;
    buildLightTiles(FrameLights{}, camera.view(), camera.projection(aspect), nearPlane, true, tiles);
    for (uint32_t tile = 0; tile < lightTileCount; ++tile) CHECK(lightTileEntry(tiles, tile, 0) == lightTileEnd);
}

TEST_CASE("a small light in front of the camera is in the tiles around where it is seen, and not in the others")
{
    const Camera camera = makeCamera();
    // Straight ahead, 10 metres away, reaching 1 metre: it is seen in the middle of the picture.
    const FrameLights lights = lightsAt({{0.0f, 0.0f, -10.0f, 1.0f}});
    LightTileData tiles;
    buildLightTiles(lights, camera.view(), camera.projection(aspect), nearPlane, true, tiles);

    const int middle = tileOfWorldPoint({0.0f, 0.0f, -10.0f}, camera.view(), camera.projection(aspect));
    REQUIRE(middle >= 0);
    CHECK(contains(listOf(tiles, static_cast<uint32_t>(middle)), 0));
    CHECK(listOf(tiles, 0).empty());                              // the top left corner
    CHECK(listOf(tiles, lightTileCount - 1).empty());             // the bottom right corner
    CHECK(listOf(tiles, lightTilesX - 1).empty());                // the top right corner
    uint32_t tilesWithIt = 0;
    for (uint32_t tile = 0; tile < lightTileCount; ++tile) tilesWithIt += contains(listOf(tiles, tile), 0) ? 1 : 0;
    CHECK(tilesWithIt >= 1);
    CHECK(tilesWithIt <= 9); // a small light is a few tiles
}

TEST_CASE("a light behind the camera is in no list, and one the camera is inside of is in every list")
{
    const Camera camera = makeCamera();
    const FrameLights lights = lightsAt({{0.0f, 0.0f, 20.0f, 5.0f}, {0.0f, 0.0f, 0.0f, 5.0f}});
    LightTileData tiles;
    buildLightTiles(lights, camera.view(), camera.projection(aspect), nearPlane, true, tiles);
    for (uint32_t tile = 0; tile < lightTileCount; ++tile) {
        const std::vector<uint32_t> list = listOf(tiles, tile);
        CHECK_FALSE(contains(list, 0));
        CHECK(contains(list, 1));
    }
}

TEST_CASE("a light wholly outside the picture is in no list")
{
    const Camera camera = makeCamera();
    const FrameLights lights = lightsAt({{200.0f, 0.0f, -10.0f, 2.0f}, {0.0f, -300.0f, -10.0f, 2.0f}});
    LightTileData tiles;
    buildLightTiles(lights, camera.view(), camera.projection(aspect), nearPlane, true, tiles);
    for (uint32_t tile = 0; tile < lightTileCount; ++tile) CHECK(listOf(tiles, tile).empty());
}

TEST_CASE("a tile keeps the first 32 lights that reach it, which are the nearest, and the lists end with the mark when they are not full")
{
    const Camera camera = makeCamera();
    FrameLights lights;
    for (uint32_t i = 0; i < 60; ++i) { // 60 lights that all reach the middle of the picture, nearest first
        lights.pointLights[i].positionRadius = {0.0f, 0.0f, -5.0f - static_cast<float>(i) * 0.1f, 3.0f};
    }
    lights.pointLightCount = 60;
    LightTileData tiles;
    buildLightTiles(lights, camera.view(), camera.projection(aspect), nearPlane, true, tiles);
    const int middle = tileOfWorldPoint({0.0f, 0.0f, -5.0f}, camera.view(), camera.projection(aspect));
    REQUIRE(middle >= 0);
    const std::vector<uint32_t> list = listOf(tiles, static_cast<uint32_t>(middle));
    REQUIRE(list.size() == lightTileSlots);
    for (uint32_t slot = 0; slot < lightTileSlots; ++slot) CHECK(list[slot] == slot); // lights 0 to 31, in order
    // A tile that few lights reach ends its list at once.
    const FrameLights one = lightsAt({{0.0f, 0.0f, -10.0f, 0.5f}});
    buildLightTiles(one, camera.view(), camera.projection(aspect), nearPlane, true, tiles);
    const std::vector<uint32_t> short1 = listOf(tiles, static_cast<uint32_t>(middle));
    CHECK(short1.size() <= 1);
    CHECK(lightTileEntry(tiles, static_cast<uint32_t>(middle), lightTileSlots - 1) == lightTileEnd);
}

TEST_CASE("every pixel a light reaches has it in its list: random lights and cameras, and points inside each light's reach")
{
    std::mt19937 random(2024);
    const auto between = [&](float low, float high) { return low + (high - low) * static_cast<float>(random() % 100001) / 100000.0f; };
    int checked = 0;
    for (int round = 0; round < 300; ++round) {
        Camera camera;
        camera.position = {between(-20, 20), between(-20, 20), between(-20, 20)};
        camera.target = camera.position + normalize(Vec3{between(-1, 1), between(-1, 1), between(-1, 1)} + Vec3{0.0f, 0.0f, 0.001f});
        camera.up = Vec3{0.0f, 1.0f, 0.0f}; // the random direction is never straight up or down in practice; a near miss is a thin chance and the look-at copes
        camera.fovY = Angle::degrees(between(30.0f, 100.0f));
        camera.nearPlane = between(0.05f, 1.0f);
        camera.farPlane = 200.0f;
        const float shape = between(0.6f, 2.4f);
        FrameLights lights;
        lights.pointLightCount = 20;
        for (uint32_t i = 0; i < lights.pointLightCount; ++i) {
            lights.pointLights[i].positionRadius = {between(-40, 40), between(-40, 40), between(-40, 40), between(0.2f, 15.0f)};
        }
        const Mat4 view = camera.view();
        const Mat4 projection = camera.projection(shape);
        LightTileData tiles;
        buildLightTiles(lights, view, projection, camera.nearPlane, true, tiles);
        // Points in each light's sphere: if one is in the picture, its tile must list the light.
        for (uint32_t i = 0; i < lights.pointLightCount; ++i) {
            const Vec4 light = lights.pointLights[i].positionRadius;
            for (int sample = 0; sample < 12; ++sample) {
                Vec3 offset{between(-1, 1), between(-1, 1), between(-1, 1)};
                if (lengthSquared(offset) > 1.0f || lengthSquared(offset) < 1e-6f) continue;
                const Vec3 point = Vec3{light.x, light.y, light.z} + offset * light.w;
                const int tile = tileOfWorldPoint(point, view, projection);
                if (tile < 0) continue;
                // Skip a light that more than 32 others share a tile with: the tile keeps only 32, which is allowed. (20 lights here, so it never is.)
                CHECK(contains(listOf(tiles, static_cast<uint32_t>(tile)), i));
                ++checked;
            }
        }
    }
    CHECK(checked > 500); // the test looked at something
}

TEST_CASE("with light culling off every light is in every list, nearest first, up to 32")
{
    const Camera camera = makeCamera();
    FrameLights lights;
    for (uint32_t i = 0; i < 40; ++i) lights.pointLights[i].positionRadius = {500.0f, 0.0f, -10.0f, 0.5f}; // far to the side: no tile is reached
    lights.pointLightCount = 40;
    LightTileData tiles;
    buildLightTiles(lights, camera.view(), camera.projection(aspect), nearPlane, true, tiles);
    CHECK(listOf(tiles, 5).empty());
    buildLightTiles(lights, camera.view(), camera.projection(aspect), nearPlane, false, tiles);
    for (uint32_t tile = 0; tile < lightTileCount; ++tile) {
        const std::vector<uint32_t> list = listOf(tiles, tile);
        REQUIRE(list.size() == lightTileSlots);
        CHECK(list.front() == 0);
        CHECK(list.back() == lightTileSlots - 1);
    }
}

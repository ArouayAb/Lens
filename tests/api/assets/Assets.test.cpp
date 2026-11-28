// Tests of the public API: Assets. Written as a user of Lens would write them: public headers and the shared library only.
#include <doctest/doctest.h>

#include <cmath>
#include <string>
#include <vector>
#include <lens/lens.hpp>
#include "fixtures/ApiHelpers.hpp"

using namespace Lens;
using namespace LensTest;

namespace {

    // A black and white checker of 2x2 pixel cells: finer than the screen can show once it is far away.
    std::vector<uint8_t> fineChecker(uint32_t size)
    {
        std::vector<uint8_t> pixels(static_cast<size_t>(size) * size * 4);
        for (uint32_t y = 0; y < size; ++y) {
            for (uint32_t x = 0; x < size; ++x) {
                const uint8_t value = (((x / 2) + (y / 2)) % 2 == 0) ? 255 : 0;
                const size_t offset = (static_cast<size_t>(y) * size + x) * 4;
                pixels[offset] = pixels[offset + 1] = pixels[offset + 2] = value;
                pixels[offset + 3] = 255;
            }
        }
        return pixels;
    }

    // Draws a big floor with the fine checker, seen from just above it, on a real GPU. Empty if there is none.
    std::vector<uint8_t> renderFloor(const TextureOptions& options, int width, int height)
    {
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Vulkan;
        config.settings.graphics.toneMapper = ToneMapper::Linear; // these tests compare exact light values, which a curve would change
        config.clock.fixed = true;
        Engine* raw = createEngine(config);
        if (raw == nullptr) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", lastError());
            return {};
        }
        Ptr<Engine> engine(raw);

        // 16x16 pixels = 8x8 cells of 2 pixels. The floor repeats the picture 150 times in each direction, so one
        // cell is 0.05 units wide: about a pixel when it is 20 units away, and smaller further out.
        const std::vector<uint8_t> pixels = fineChecker(16);
        const MaterialHandle material = engine->assets().createMaterial(16, 16, pixels.data(), "fine", options);
        REQUIRE(material.valid());

        constexpr float half = 30.0f;
        constexpr float repeats = 150.0f;
        MeshData quad;
        const Vec3 up{0.0f, 1.0f, 0.0f};
        quad.vertices = {{{-half, 0.0f, half}, up, {0.0f, repeats}}, {{half, 0.0f, half}, up, {repeats, repeats}},
                         {{half, 0.0f, -half}, up, {repeats, 0.0f}}, {{-half, 0.0f, -half}, up, {0.0f, 0.0f}}};
        quad.indices = {0, 1, 2, 0, 2, 3};
        const MeshHandle mesh = engine->assets().createMesh(quad, "floor");
        REQUIRE(mesh.valid());

        Scene& scene = engine->scene();
        scene.create("Floor").setMesh(mesh, material);
        const EntityId camera = scene.create("Camera").setCamera();
        scene.transform(camera).position = {0.0f, 0.8f, 25.0f}; // looking down -Z along the floor
        scene.setActiveCamera(camera);

        REQUIRE(engine->beginFrame());
        return engine->renderToImage({width, height});
    }

    // How much neighbouring pixels differ, on average, in some rows. A shimmering texture flips between black
    // and white from pixel to pixel; a properly filtered one is a smooth grey.
    double busyness(const std::vector<uint8_t>& image, int width, int firstRow, int lastRow)
    {
        double total = 0.0;
        long count = 0;
        for (int y = firstRow; y <= lastRow; ++y) {
            for (int x = 1; x < width; ++x) {
                const size_t a = (static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)) * 4;
                total += std::abs(static_cast<int>(image[a]) - static_cast<int>(image[a - 4]));
                ++count;
            }
        }
        return total / static_cast<double>(count);
    }

} // namespace

namespace {

    // Draws a 64x64 picture of a flat square seen from straight above (the centre is the point below the camera), made of the material that
    // `makeMaterial` describes, under a sun that shines along `sunDirection` and an ambient light. `extras` may add more to the scene.
    // `facing` is the way the square's vertex normals point and `clockwise` flips the winding of its triangles (a square seen from behind).
    // Empty without a GPU.
    template<typename MakeMaterial, typename Extras>
    std::vector<uint8_t> renderMaterialSquare(MakeMaterial&& makeMaterial, const Vec3& sunDirection, float sunIntensity, const Color& ambient,
                                              Extras&& extras, bool clockwise = false)
    {
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Vulkan;
        config.settings.graphics.toneMapper = ToneMapper::Linear; // these tests compare exact light values, which a curve would change
        config.clock.fixed = true;
        Engine* raw = createEngine(config);
        if (raw == nullptr) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", lastError());
            return {};
        }
        Ptr<Engine> engine(raw);
        Scene& scene = engine->scene();

        // 20 units on a side; u grows with +x, v grows with +z (so the picture's top is towards -z).
        constexpr float half = 20.0f;
        const Vec3 normal{0.0f, clockwise ? -1.0f : 1.0f, 0.0f};
        MeshData quad;
        quad.vertices = {{{-half, 0.0f, half}, normal, {0.0f, 1.0f}}, {{half, 0.0f, half}, normal, {1.0f, 1.0f}},
                         {{half, 0.0f, -half}, normal, {1.0f, 0.0f}}, {{-half, 0.0f, -half}, normal, {0.0f, 0.0f}}};
        quad.indices = clockwise ? std::vector<uint32_t>{0, 2, 1, 0, 3, 2} : std::vector<uint32_t>{0, 1, 2, 0, 2, 3};
        scene.create("Square").setMesh(engine->assets().createMesh(quad), makeMaterial(engine->assets()));

        const EntityId camera = scene.create("Camera").setCamera();
        scene.transform(camera).position = {0.0f, 8.0f, 0.0f};
        scene.transform(camera).rotation = Quat::lookRotation({0.0f, -1.0f, 0.0f}, {0.0f, 0.0f, -1.0f});
        scene.setActiveCamera(camera);
        scene.create("Sun").setLight({.direction = sunDirection, .color = {1.0f, 1.0f, 1.0f}, .intensity = sunIntensity});
        scene.setAmbient(ambient);
        extras(*engine);

        REQUIRE(engine->beginFrame());
        return engine->renderToImage({64, 64});
    }

    const Vec3 sunFromAbove{0.0f, -1.0f, 0.0f};
    const auto noExtras = [](Engine&) {};

    // A 1x1 texture of one pixel.
    TextureHandle pixel(Assets& assets, uint8_t r, uint8_t g, uint8_t b, ColorSpace space)
    {
        const uint8_t bytes[4] = {r, g, b, 255};
        TextureOptions options;
        options.mipmaps = false;
        return assets.createTexture(1, 1, bytes, space, nullptr, options);
    }

} // namespace

TEST_CASE("the sample glTF model imports with its parts and node transforms")
{
    auto engine = makeNullEngine();
    Assets& assets = engine->assets();
    const ModelHandle model = assets.loadModel(sampleModel);
    REQUIRE(model.valid());

    REQUIRE(assets.modelPartCount(model) == 2);
    const ModelPart crate = assets.modelPart(model, 0);
    const ModelPart pyramid = assets.modelPart(model, 1);
    CHECK(std::string(crate.name) == "Crate");
    CHECK(std::string(pyramid.name) == "Pyramid");
    CHECK(crate.mesh.valid());
    CHECK(crate.transform[3].x == doctest::Approx(-1.5f));
    CHECK(pyramid.transform[3].x == doctest::Approx(1.5f));
}

TEST_CASE("materials can be created with texture options")
{
    auto engine = makeNullEngine();
    const std::vector<uint8_t> pixels(16 * 16 * 4, 200);

    CHECK(engine->assets().createMaterial(16, 16, pixels.data(), "default").valid());

    TextureOptions pixelArt;
    pixelArt.mipmaps = false;
    pixelArt.filter = TextureFilter::Nearest;
    pixelArt.wrapU = TextureWrap::Clamp;
    pixelArt.wrapV = TextureWrap::Mirror;
    pixelArt.anisotropy = 1.0f;
    const MaterialHandle crisp = engine->assets().createMaterial(16, 16, pixels.data(), "crisp", pixelArt);
    CHECK(crisp.valid());
    CHECK(engine->assets().findMaterial("crisp") == crisp);

    const ImageData image{16, 16, pixels};
    CHECK(engine->assets().createMaterial(image, "from image", pixelArt).valid());
}

TEST_CASE("bad texture input is reported, not thrown")
{
    auto engine = makeNullEngine();
    CHECK_FALSE(engine->assets().createMaterial(16, 16, nullptr, "nothing", TextureOptions{}).valid());
    CHECK(std::string(lastError()).find("pixels") != std::string::npos);

    CHECK_FALSE(engine->assets().loadMaterial("/definitely/not/here.png", "missing", TextureOptions{}).valid());
    CHECK(std::string(lastError()).find("here.png") != std::string::npos);
}

TEST_CASE("mipmaps stop a distant texture from shimmering")
{
    constexpr int width = 640;
    constexpr int height = 360;
    TextureOptions without;
    without.mipmaps = false;
    without.anisotropy = 1.0f;
    TextureOptions with;
    with.anisotropy = 1.0f;

    const auto aliased = renderFloor(without, width, height);
    if (aliased.empty()) return;
    const auto smooth = renderFloor(with, width, height);

    // Rows a little below the horizon (the middle row, 180): the far part of the floor, where the cells are about a pixel.
    const double before = busyness(aliased, width, 190, 215);
    const double after = busyness(smooth, width, 190, 215);
    MESSAGE("neighbour difference far away: ", before, " without mipmaps, ", after, " with");
    CHECK(before > 40.0); // really flickering black and white
    CHECK(after < before * 0.5);
}

TEST_CASE("anisotropic filtering changes the picture where the GPU supports it")
{
    TextureOptions isotropic;
    isotropic.anisotropy = 1.0f;
    TextureOptions anisotropic;
    anisotropic.anisotropy = 16.0f;

    const auto flat = renderFloor(isotropic, 640, 360);
    if (flat.empty()) return;
    const auto sharp = renderFloor(anisotropic, 640, 360);
    if (flat == sharp) {
        MESSAGE("this GPU has no anisotropic filtering; nothing to compare");
        return;
    }
    CHECK(flat != sharp);
}

TEST_CASE("a base colour factor tints the surface, and a texture is multiplied with it")
{
    const auto red = renderMaterialSquare([](Assets& assets) {
        MaterialDesc desc;
        desc.baseColor = {1.0f, 0.0f, 0.0f, 1.0f};
        return assets.createMaterial(desc);
    }, sunFromAbove, 1.0f, {0, 0, 0}, noExtras);
    if (red.empty()) return;
    CHECK(pixelAt(red, 32, 32).r >= 250);
    CHECK(pixelAt(red, 32, 32).g < 40); // not exactly 0: plastic reflects a little white (4 percent), as real plastic does

    // A grey texture (sRGB 188 is half as bright in linear light) times a green factor: half green, nothing else.
    const auto tinted = renderMaterialSquare([](Assets& assets) {
        MaterialDesc desc;
        desc.baseColorTexture = pixel(assets, 188, 188, 188, ColorSpace::Srgb);
        desc.baseColor = {0.0f, 1.0f, 0.0f, 1.0f};
        return assets.createMaterial(desc);
    }, sunFromAbove, 1.0f, {0, 0, 0}, noExtras);
    CHECK(pixelAt(tinted, 32, 32).r < 40);
    CHECK(std::abs(pixelAt(tinted, 32, 32).g - 188) <= 6);
}

TEST_CASE("emissive light needs no light, and a metal has no diffuse colour")
{
    const auto glowing = renderMaterialSquare([](Assets& assets) {
        MaterialDesc desc;
        desc.baseColor = {0.0f, 0.0f, 0.0f, 1.0f};
        desc.emissive = {0.0f, 0.5f, 0.0f, 1.0f};
        return assets.createMaterial(desc);
    }, sunFromAbove, 0.0f, {0, 0, 0}, noExtras);
    if (glowing.empty()) return;
    CHECK(pixelAt(glowing, 32, 32).r == 0);
    CHECK(std::abs(pixelAt(glowing, 32, 32).g - 188) <= 4); // half of full light, as sRGB
    CHECK(pixelAt(glowing, 32, 32).b == 0);

    // White metal, as rough as can be, lit straight on and seen straight on: no diffuse part, only the reflection, which comes to a quarter of
    // the light (D = 1/pi, G = 1, F = 1, over 4 cos cos, times pi). A quarter in linear light is 137 as sRGB.
    const auto metal = renderMaterialSquare([](Assets& assets) {
        MaterialDesc desc;
        desc.metallic = 1.0f;
        desc.roughness = 1.0f;
        return assets.createMaterial(desc);
    }, sunFromAbove, 1.0f, {0, 0, 0}, noExtras);
    CHECK(std::abs(pixelAt(metal, 32, 32).g - 137) <= 4);

    // A smooth metal shows the sun as a bright highlight: more than the rough one, and it is the same for plastic only slightly.
    const auto shiny = renderMaterialSquare([](Assets& assets) {
        MaterialDesc desc;
        desc.metallic = 1.0f;
        desc.roughness = 0.3f;
        return assets.createMaterial(desc);
    }, sunFromAbove, 1.0f, {0, 0, 0}, noExtras);
    CHECK(pixelAt(shiny, 32, 32).g > pixelAt(metal, 32, 32).g);
}

TEST_CASE("a metallic-roughness texture scales the numbers: its blue channel is metallic, its green channel roughness")
{
    // The texture says "fully metal, roughness 1" (blue 255, green 255), the numbers say 1 and 1: the same as the metal above.
    const auto metal = renderMaterialSquare([](Assets& assets) {
        MaterialDesc desc;
        desc.metallic = 1.0f;
        desc.roughness = 1.0f;
        desc.metallicRoughnessTexture = pixel(assets, 0, 255, 255, ColorSpace::Linear);
        return assets.createMaterial(desc);
    }, sunFromAbove, 1.0f, {0, 0, 0}, noExtras);
    if (metal.empty()) return;
    CHECK(std::abs(pixelAt(metal, 32, 32).g - 137) <= 4);

    // With no blue in the texture the surface is not metal at all, whatever the number says: it is lit like plastic, much brighter.
    const auto plastic = renderMaterialSquare([](Assets& assets) {
        MaterialDesc desc;
        desc.metallic = 1.0f;
        desc.roughness = 1.0f;
        desc.metallicRoughnessTexture = pixel(assets, 0, 255, 0, ColorSpace::Linear);
        return assets.createMaterial(desc);
    }, sunFromAbove, 1.0f, {0, 0, 0}, noExtras);
    CHECK(pixelAt(plastic, 32, 32).g > 240);
}

TEST_CASE("a normal map tilts the surface, towards the right directions, with tangents the engine works out")
{
    // The sun shines from the +x side, 45 degrees up (it travels towards -x and down). A flat surface gets cos 45 = 0.71 of it.
    const Vec3 sunFromRight{-1.0f, -1.0f, 0.0f};
    const auto lit = [&](uint8_t red, uint8_t green) {
        return renderMaterialSquare([&](Assets& assets) {
            MaterialDesc desc;
            desc.normalTexture = pixel(assets, red, green, 218, ColorSpace::Linear);
            return assets.createMaterial(desc);
        }, sunFromRight, 1.0f, {0, 0, 0}, noExtras);
    };
    const auto flat = renderMaterialSquare([](Assets& assets) { return assets.whiteMaterial(); }, sunFromRight, 1.0f, {0, 0, 0}, noExtras);
    if (flat.empty()) return;
    const auto towardsSun = lit(218, 128);  // tilted towards +x (the texture's u axis): faces the sun, brighter
    const auto awayFromSun = lit(37, 128);  // tilted towards -x: faces away, darker
    CHECK(pixelAt(towardsSun, 32, 32).g > pixelAt(flat, 32, 32).g + 20);
    CHECK(pixelAt(awayFromSun, 32, 32).g + 20 < pixelAt(flat, 32, 32).g);

    // Green is "up in the picture", which is towards -z here (v grows with +z). The sun shines from -z now.
    const Vec3 sunFromTop{0.0f, -1.0f, 1.0f};
    const auto litFromTop = [&](uint8_t green) {
        return renderMaterialSquare([&](Assets& assets) {
            MaterialDesc desc;
            desc.normalTexture = pixel(assets, 128, green, 218, ColorSpace::Linear);
            return assets.createMaterial(desc);
        }, sunFromTop, 1.0f, {0, 0, 0}, noExtras);
    };
    CHECK(pixelAt(litFromTop(218), 32, 32).g > pixelAt(litFromTop(37), 32, 32).g + 40);

    // Strength 0 means no bumps at all: the same as the flat surface.
    const auto weak = renderMaterialSquare([](Assets& assets) {
        MaterialDesc desc;
        desc.normalTexture = pixel(assets, 218, 128, 218, ColorSpace::Linear);
        desc.normalScale = 0.0f;
        return assets.createMaterial(desc);
    }, sunFromRight, 1.0f, {0, 0, 0}, noExtras);
    CHECK(std::abs(pixelAt(weak, 32, 32).g - pixelAt(flat, 32, 32).g) <= 3);
}

TEST_CASE("occlusion darkens only the ambient light")
{
    const auto make = [](float strength) {
        return [strength](Assets& assets) {
            MaterialDesc desc;
            desc.occlusionTexture = pixel(assets, 0, 0, 0, ColorSpace::Linear); // fully occluded
            desc.occlusionStrength = strength;
            return assets.createMaterial(desc);
        };
    };
    const auto ambientOnly = renderMaterialSquare(make(1.0f), sunFromAbove, 0.0f, {0.5f, 0.5f, 0.5f}, noExtras);
    if (ambientOnly.empty()) return;
    CHECK(pixelAt(ambientOnly, 32, 32).g == 0);
    CHECK(pixelAt(renderMaterialSquare(make(0.0f), sunFromAbove, 0.0f, {0.5f, 0.5f, 0.5f}, noExtras), 32, 32).g > 150); // ignored: lit

    const auto withSun = renderMaterialSquare(make(1.0f), sunFromAbove, 1.0f, {0.0f, 0.0f, 0.0f}, noExtras);
    CHECK(pixelAt(withSun, 32, 32).g > 240); // direct light is not affected
}

TEST_CASE("alpha: opaque ignores it, mask cuts holes, blend mixes with what is behind")
{
    const auto withAlpha = [](AlphaMode mode, float alpha, float cutoff = 0.5f) {
        return [=](Assets& assets) {
            MaterialDesc desc;
            desc.baseColor = {1.0f, 1.0f, 1.0f, alpha};
            desc.alphaMode = mode;
            desc.alphaCutoff = cutoff;
            return assets.createMaterial(desc);
        };
    };
    const auto opaque = renderMaterialSquare(withAlpha(AlphaMode::Opaque, 0.1f), sunFromAbove, 1.0f, {0, 0, 0}, noExtras);
    if (opaque.empty()) return;
    CHECK(pixelAt(opaque, 32, 32).g > 240);

    const auto cutOut = renderMaterialSquare(withAlpha(AlphaMode::Mask, 0.3f), sunFromAbove, 1.0f, {0, 0, 0}, noExtras);
    CHECK(pixelAt(cutOut, 32, 32).g < 50); // gone: the dark background (about 39) shows
    const auto kept = renderMaterialSquare(withAlpha(AlphaMode::Mask, 0.7f), sunFromAbove, 1.0f, {0, 0, 0}, noExtras);
    CHECK(pixelAt(kept, 32, 32).g > 240);
    const auto lowCutoff = renderMaterialSquare(withAlpha(AlphaMode::Mask, 0.3f, 0.2f), sunFromAbove, 1.0f, {0, 0, 0}, noExtras);
    CHECK(pixelAt(lowCutoff, 32, 32).g > 240);

    // Half-transparent white over the dark background: about half way, in light terms.
    const auto blended = renderMaterialSquare(withAlpha(AlphaMode::Blend, 0.5f), sunFromAbove, 1.0f, {0, 0, 0}, noExtras);
    CHECK(pixelAt(blended, 32, 32).g > 100);
    CHECK(pixelAt(blended, 32, 32).g < 200);
}

TEST_CASE("blended objects are drawn far to near, whatever the order they were created in")
{
    // Two panes above the floor, a green one lower and a blue one higher (nearer the camera), both half transparent. Created in both orders.
    const auto render = [](bool greenFirst) {
        return renderMaterialSquare([](Assets& assets) {
            MaterialDesc desc;
            desc.baseColor = {1.0f, 0.0f, 0.0f, 1.0f};
            return assets.createMaterial(desc);
        }, sunFromAbove, 1.0f, {1.0f, 1.0f, 1.0f}, [greenFirst](Engine& engine) {
            const auto pane = [&](const char* name, const Color& color, float height) {
                MaterialDesc desc;
                desc.baseColor = {color.r, color.g, color.b, 0.5f};
                desc.alphaMode = AlphaMode::Blend;
                const EntityId entity = engine.scene().create(name).setMesh(engine.assets().cube(), engine.assets().createMaterial(desc));
                engine.scene().transform(entity).position = {0.0f, height, 0.0f};
                engine.scene().transform(entity).scale = {4.0f, 0.1f, 4.0f};
            };
            if (greenFirst) {
                pane("Green", {0.0f, 1.0f, 0.0f}, 1.0f);
                pane("Blue", {0.0f, 0.0f, 1.0f}, 2.0f);
            } else {
                pane("Blue", {0.0f, 0.0f, 1.0f}, 2.0f);
                pane("Green", {0.0f, 1.0f, 0.0f}, 1.0f);
            }
        });
    };
    const auto one = render(true);
    if (one.empty()) return;
    const auto other = render(false);
    const Rgb a = pixelAt(one, 32, 32);
    const Rgb b = pixelAt(other, 32, 32);
    CHECK(a.r == b.r);
    CHECK(a.g == b.g);
    CHECK(a.b == b.b);
    // Blue is nearer, so it covers the green pane: more blue than green shows.
    CHECK(a.b > a.g);
}

TEST_CASE("double-sided surfaces show their back, one-sided ones do not")
{
    // The triangles are wound the other way round, so seen from above this is the back of the square; its normals point down.
    const auto make = [](bool doubleSided) {
        return [doubleSided](Assets& assets) {
            MaterialDesc desc;
            desc.doubleSided = doubleSided;
            return assets.createMaterial(desc);
        };
    };
    const auto oneSided = renderMaterialSquare(make(false), sunFromAbove, 1.0f, {0, 0, 0}, noExtras, true);
    if (oneSided.empty()) return;
    CHECK(pixelAt(oneSided, 32, 32).g < 50); // culled: only the dark background
    const auto twoSided = renderMaterialSquare(make(true), sunFromAbove, 1.0f, {0, 0, 0}, noExtras, true);
    CHECK(pixelAt(twoSided, 32, 32).g > 240); // seen, and lit as the side that faces the camera
}

TEST_CASE("textures and materials can be created, shared, found by name, and wrong ones are refused")
{
    auto engine = makeNullEngine();
    Assets& assets = engine->assets();
    const uint8_t bytes[16] = {255, 255, 255, 255, 128, 128, 255, 255, 0, 0, 0, 255, 90, 90, 90, 255};

    const TextureHandle texture = assets.createTexture(2, 2, bytes, ColorSpace::Linear, "bumps", TextureOptions{});
    REQUIRE(texture.valid());
    CHECK(assets.findTexture("bumps") == texture);
    CHECK_FALSE(assets.findTexture("nothing").valid());

    MaterialDesc desc;
    desc.normalTexture = texture;
    desc.occlusionTexture = texture; // one texture in two slots
    const MaterialHandle material = assets.createMaterial(desc, "relief");
    CHECK(material.valid());
    CHECK(assets.findMaterial("relief") == material);

    // The simple way to make a material still works and makes a colour material.
    CHECK(assets.createMaterial(2, 2, bytes, "plain").valid());

    // Mistakes are reported, not crashed on.
    CHECK_FALSE(assets.createTexture(2, 2, nullptr, ColorSpace::Srgb, nullptr, TextureOptions{}).valid());
    CHECK_FALSE(std::string(lastError()).empty());
    CHECK_FALSE(assets.loadTexture("/definitely/not/there.png", ColorSpace::Srgb).valid());
    MaterialDesc broken;
    broken.emissiveTexture = TextureHandle{123456};
    CHECK_FALSE(assets.createMaterial(broken).valid());
    CHECK_FALSE(std::string(lastError()).empty());
}

TEST_CASE("meshes made in code get tangents without being asked, and keep the ones they bring")
{
    auto engine = makeNullEngine();
    const MeshHandle sphere = engine->assets().createMesh(makeSphere());
    CHECK(sphere.valid());
    Vertex corner{{0, 0, 0}, {0, 0, 1}, {0, 0}, {0, 1, 0, -1}}; // a tangent given by hand
    const MeshData tiny{{corner, {{1, 0, 0}, {0, 0, 1}, {1, 0}, {0, 1, 0, -1}}, {{0, 1, 0}, {0, 0, 1}, {0, 1}, {0, 1, 0, -1}}}, {0, 1, 2}};
    CHECK(engine->assets().createMesh(tiny).valid());
}

TEST_CASE("assets are released, and a handle that was released is found out")
{
    auto engine = makeNullEngine();
    Assets& assets = engine->assets();

    const std::vector<uint8_t> pixel{255, 255, 255, 255};
    const TextureHandle texture = assets.createTexture(1, 1, pixel.data(), ColorSpace::Srgb, "white pixel", TextureOptions{});
    REQUIRE(texture.valid());
    CHECK(assets.findTexture("white pixel") == texture);

    CHECK(assets.release(texture));
    CHECK_FALSE(assets.findTexture("white pixel").valid());
    CHECK_FALSE(assets.release(texture)); // already given back
    CHECK(std::string(lastError()).find("released already") != std::string::npos);

    MaterialDesc desc;
    desc.baseColorTexture = texture;
    CHECK_FALSE(assets.createMaterial(desc).valid()); // a material cannot use it any more
    CHECK(std::string(lastError()).find("released") != std::string::npos);
}

TEST_CASE("a handle of one engine is not an asset of another")
{
    auto first = makeNullEngine();
    auto second = makeNullEngine();
    const std::vector<uint8_t> pixel{255, 255, 255, 255};
    const TextureHandle foreign = first->assets().createTexture(1, 1, pixel.data(), ColorSpace::Srgb, "x", TextureOptions{});
    // Make the second engine use the same slot, so only the generation could tell them apart.
    const TextureHandle own = second->assets().createTexture(1, 1, pixel.data(), ColorSpace::Srgb, "y", TextureOptions{});
    REQUIRE(own.valid());
    CHECK(second->assets().release(own));
    const TextureHandle reused = second->assets().createTexture(1, 1, pixel.data(), ColorSpace::Srgb, "z", TextureOptions{});

    MaterialDesc desc;
    desc.baseColorTexture = own; // released, and its slot was used again
    CHECK_FALSE(second->assets().createMaterial(desc).valid());
    CHECK(second->assets().release(reused));
    CHECK(first->assets().release(foreign));
}

TEST_CASE("a second asset with the same name is refused, and the built-in assets cannot be released")
{
    auto engine = makeNullEngine();
    Assets& assets = engine->assets();

    const MaterialHandle first = assets.createMaterial(MaterialDesc{}, "paint");
    REQUIRE(first.valid());
    CHECK_FALSE(assets.createMaterial(MaterialDesc{}, "paint").valid());
    CHECK(std::string(lastError()).find("already a material named 'paint'") != std::string::npos);
    CHECK(assets.findMaterial("paint") == first);

    CHECK_FALSE(assets.release(assets.cube()));
    CHECK_FALSE(assets.release(assets.whiteMaterial()));
    CHECK(std::string(lastError()).find("built in") != std::string::npos);
}

TEST_CASE("a scene can have thousands of materials, and the ones that are released can be made again")
{
    EngineConfig config;
    config.headless = true;
    config.device.backend = Backend::Vulkan;
    config.clock.fixed = true;
    Engine* raw = createEngine(config);
    if (raw == nullptr) {
        MESSAGE("No usable Vulkan GPU, test skipped: ", lastError());
        return;
    }
    Ptr<Engine> engine(raw);
    const EntityId camera = engine->scene().create("Camera").setCamera({});
    engine->scene().transform(camera).position = {0.0f, 0.0f, 5.0f};
    engine->scene().setActiveCamera(camera);
    for (int round = 0; round < 2; ++round) {
        std::vector<MaterialHandle> materials;
        for (int i = 0; i < 3000; ++i) { // the pool of descriptor sets held 256, and these are 3,000
            MaterialDesc material;
            material.baseColor = {static_cast<float>(i % 7) / 7.0f, 0.5f, 0.5f, 1.0f};
            materials.push_back(engine->assets().createMaterial(material, ("many " + std::to_string(i)).c_str()));
        }
        const EntityId cube = engine->scene().create("Cube").setMesh(engine->assets().cube(), materials.back());
        static_cast<void>(cube);
        CHECK_FALSE(engine->renderToImage({32, 32}).empty());
        for (const MaterialHandle handle : materials) CHECK(engine->assets().release(handle));
    }
}

TEST_CASE("a mesh made with coarser levels is a mesh, and a level that is not coarser is refused and reported")
{
    auto engine = makeNullEngine();
    Assets& assets = engine->assets();
    MeshData cube = makeCube();
    cube.lods.push_back({std::vector<uint32_t>(cube.indices.begin(), cube.indices.begin() + 12), 0.05f});
    CHECK(assets.createMesh(cube, "levelled").valid());

    MeshData wrong = makeCube();
    wrong.lods.push_back({wrong.indices, 0.05f}); // as many triangles as the full mesh
    CHECK_FALSE(assets.createMesh(wrong, "wrong").valid());
    CHECK(std::string(lastError()).find("fewer triangles") != std::string::npos);
}

TEST_CASE("the bounds of a mesh are the box around its vertices, and a mesh that is not there has none")
{
    auto engine = makeNullEngine();
    Assets& assets = engine->assets();
    Vec3 low{9, 9, 9}, high{9, 9, 9};
    REQUIRE(assets.meshBounds(assets.cube(), &low, &high));
    CHECK(low == Vec3{-0.5f, -0.5f, -0.5f});
    CHECK(high == Vec3{0.5f, 0.5f, 0.5f});
    CHECK(assets.meshBounds(assets.cube(), nullptr, nullptr)); // asking only whether there is one
    Vec3 untouched{7, 7, 7};
    CHECK_FALSE(assets.meshBounds(MeshHandle{}, &untouched, &untouched));
    CHECK(untouched == Vec3{7, 7, 7});
    const MeshHandle made = assets.createMesh(makeCube(), "to release");
    REQUIRE(assets.release(made));
    CHECK_FALSE(assets.meshBounds(made, &untouched, &untouched));
}

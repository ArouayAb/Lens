// Tests of ShaderReflection: checking the compiled shaders against what the code gives them.
#include <doctest/doctest.h>
#include "engine/render/Renderer.hpp"
#include "engine/materials/MaterialUniforms.hpp"
#include "engine/frame/FrameUniforms.hpp"

#include "rhi/vulkan/pipeline/EmbeddedShaders.hpp"
#include "rhi/vulkan/pipeline/ShaderReflection.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    using namespace Lens::Rhi::Vulkan;

    // What the renderer promises the mesh shaders.
    ShaderInterface meshInterface()
    {
        ShaderInterface expected;
        expected.vertexInputs = {{0, 3}, {1, 3}, {2, 2}, {3, 4},           // position, normal, uv, tangent
                                 {4, 4}, {5, 4}, {6, 4}, {7, 4},         // the columns of the model matrix, which each instance brings
                                 {8, 4}};                                // and its fade
        expected.bindings = {
            {0, 0, Rhi::BindingType::UniformBuffer, Rhi::ShaderStage::Vertex | Rhi::ShaderStage::Fragment, sizeof(FrameUniforms)},
            {0, 1, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment, 0}, // the shadow map
            {0, 2, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment, 0}, // the blurred cube of the environment
            {0, 4, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment, 0}, // the ambient occlusion
            {0, 5, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment, 0}, // the light probes
            {0, 6, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment, 0}, // the global illumination
            {1, 0, Rhi::BindingType::UniformBuffer, Rhi::ShaderStage::Fragment, sizeof(MaterialUniforms)},
            {1, 1, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment, 0}, // base colour
            {1, 2, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment, 0}, // metallic-roughness
            {1, 3, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment, 0}, // normal
            {1, 4, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment, 0}, // emissive
            {1, 5, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment, 0}, // occlusion
        };
        return expected;                                                    // no push constants: the matrix is per-instance data
    }

    // What the overlay renderer promises the overlay shaders.
    ShaderInterface overlayInterface()
    {
        ShaderInterface expected;
        expected.vertexInputs = {{0, 2}, {1, 2}, {2, 4}};                 // position, uv, colour
        expected.bindings = {{0, 0, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment, 0}};
        expected.pushConstantSize = 2 * sizeof(float);
        return expected;
    }

    void checkMesh(const ShaderInterface& expected)
    {
        validateShaderInterface("mesh", embeddedSpirv("mesh.vert"), embeddedSpirv("mesh.frag"), expected);
    }

} // namespace

TEST_CASE("the real shaders fit what the renderer gives them")
{
    CHECK_NOTHROW(checkMesh(meshInterface()));
    CHECK_NOTHROW(validateShaderInterface("overlay", embeddedSpirv("overlay.vert"), embeddedSpirv("overlay.frag"), overlayInterface()));
}

TEST_CASE("the shadow shaders fit what the shadow pass gives them: positions, one matrix, nothing bound")
{
    ShaderInterface expected;
    expected.vertexInputs = {{0, 3}, {4, 4}, {5, 4}, {6, 4}, {7, 4}}; // positions, and the four columns of the matrix that each instance brings
    CHECK_NOTHROW(validateShaderInterface("shadow", embeddedSpirv("shadow.vert"), embeddedSpirv("shadow.frag"), expected));

    expected.vertexInputs.pop_back(); // a pass that gives only three columns is caught
    CHECK_THROWS_WITH_AS(validateShaderInterface("shadow", embeddedSpirv("shadow.vert"), embeddedSpirv("shadow.frag"), expected), doctest::Contains("location 7"), std::runtime_error);
}

TEST_CASE("a uniform struct that drifts from the shader's block is caught with both sizes")
{
    ShaderInterface expected = meshInterface();
    expected.bindings[0].blockSize = sizeof(FrameUniforms) - 32; // as if a light was removed from the C++ struct only
    CHECK_THROWS_WITH_AS(checkMesh(expected), doctest::Contains((std::to_string(sizeof(FrameUniforms)) + " bytes").c_str()), std::runtime_error);
    CHECK_THROWS_WITH_AS(checkMesh(expected), doctest::Contains((std::to_string(sizeof(FrameUniforms) - 32) + " bytes").c_str()), std::runtime_error);
    CHECK_THROWS_WITH_AS(checkMesh(expected), doctest::Contains("'mesh'"), std::runtime_error);

    expected.bindings[0].blockSize = 0; // not checked
    CHECK_NOTHROW(checkMesh(expected));
}

TEST_CASE("the vertex layout must give every input of the vertex shader")
{
    SUBCASE("an input the layout does not have") {
        ShaderInterface expected = meshInterface();
        expected.vertexInputs.erase(expected.vertexInputs.begin() + 2); // no uv
        CHECK_THROWS_WITH_AS(checkMesh(expected), doctest::Contains("location 2"), std::runtime_error);
        CHECK_THROWS_WITH_AS(checkMesh(expected), doctest::Contains("no attribute"), std::runtime_error);
    }
    SUBCASE("an input with the wrong number of components") {
        ShaderInterface expected = meshInterface();
        expected.vertexInputs[1].components = 2; // the normal as a vec2
        CHECK_THROWS_WITH_AS(checkMesh(expected), doctest::Contains("vec3"), std::runtime_error);
        CHECK_THROWS_WITH_AS(checkMesh(expected), doctest::Contains("gives 2"), std::runtime_error);
    }
    SUBCASE("an attribute the shader does not read is harmless") {
        ShaderInterface expected = meshInterface();
        expected.vertexInputs.push_back({9, 4});
        CHECK_NOTHROW(checkMesh(expected));
    }
}

TEST_CASE("every resource the shaders use must be bound, as the right kind, and visible to the stage that uses it")
{
    SUBCASE("a missing binding") {
        ShaderInterface expected = meshInterface();
        expected.bindings.pop_back(); // no occlusion texture
        CHECK_THROWS_WITH_AS(checkMesh(expected), doctest::Contains("set 1 binding 5"), std::runtime_error);
        CHECK_THROWS_WITH_AS(checkMesh(expected), doctest::Contains("no resource bound"), std::runtime_error);
    }
    SUBCASE("the wrong kind of resource") {
        ShaderInterface expected = meshInterface();
        expected.bindings[7].type = Rhi::BindingType::UniformBuffer; // the base colour texture bound as a buffer
        CHECK_THROWS_WITH_AS(checkMesh(expected), doctest::Contains("declares something else"), std::runtime_error);
    }
    SUBCASE("a resource hidden from the stage that uses it") {
        ShaderInterface expected = meshInterface();
        expected.bindings[0].stages = Rhi::ShaderStage::Vertex; // the fragment shader reads the lights
        CHECK_THROWS_WITH_AS(checkMesh(expected), doctest::Contains("fragment shader"), std::runtime_error);
        CHECK_THROWS_WITH_AS(checkMesh(expected), doctest::Contains("visible"), std::runtime_error);
    }
}

TEST_CASE("the push constants must have the size of the struct that is sent")
{
    // The mesh shaders have none now (the matrix is per-instance data); the overlay's shader still does: a struct of two floats.
    const auto checkOverlay = [](const ShaderInterface& expected) { validateShaderInterface("overlay", embeddedSpirv("overlay.vert"), embeddedSpirv("overlay.frag"), expected); };
    ShaderInterface expected = overlayInterface();
    SUBCASE("the wrong size") {
        expected.pushConstantSize = 16;
        CHECK_THROWS_WITH_AS(checkOverlay(expected), doctest::Contains("8 bytes"), std::runtime_error);
        CHECK_THROWS_WITH_AS(checkOverlay(expected), doctest::Contains("16 bytes"), std::runtime_error);
    }
    SUBCASE("none at all") {
        expected.pushConstantSize = 0;
        CHECK_THROWS_WITH_AS(checkOverlay(expected), doctest::Contains("without any"), std::runtime_error);
    }
}

TEST_CASE("the two stages of a pair must agree about what passes between them")
{
    // The mesh vertex shader writes a normal, a uv and a world position; the overlay fragment shader reads a uv and a colour.
    ShaderInterface expected = meshInterface();
    CHECK_THROWS_AS(validateShaderInterface("mixed", embeddedSpirv("mesh.vert"), embeddedSpirv("overlay.frag"), expected), std::runtime_error);
    // Reversed: the overlay vertex shader writes a vec4 (a colour) where the mesh fragment shader reads a vec2 (a uv), and nothing where it reads the fade: refused, saying what the fragment shader reads.
    CHECK_THROWS_WITH_AS(validateShaderInterface("mixed", embeddedSpirv("overlay.vert"), embeddedSpirv("mesh.frag"), overlayInterface()),
                         doctest::Contains("fragment shader"), std::runtime_error);
}

TEST_CASE("something that is not a shader is reported, not crashed on")
{
    CHECK_THROWS_WITH_AS(validateShaderInterface("broken", {}, embeddedSpirv("mesh.frag"), meshInterface()),
                         doctest::Contains("could not be read"), std::runtime_error);
    CHECK_THROWS_AS(validateShaderInterface("broken", std::vector<uint32_t>{1, 2, 3, 4}, embeddedSpirv("mesh.frag"), meshInterface()), std::runtime_error);
}

TEST_CASE("the debug shaders fit what the debug renderer gives them")
{
    using namespace Lens::Rhi::Vulkan;
    ShaderInterface expected;
    expected.vertexInputs = {{0, 3}, {1, 4}}; // position, colour
    expected.bindings = {{0, 0, Rhi::BindingType::UniformBuffer, Rhi::ShaderStage::Vertex | Rhi::ShaderStage::Fragment, sizeof(FrameUniforms)}};
    expected.pushConstantSize = 0;
    CHECK_NOTHROW(validateShaderInterface("debug", embeddedSpirv("debug.vert"), embeddedSpirv("debug.frag"), expected));

    expected.bindings[0].blockSize = 64; // a struct that drifted
    CHECK_THROWS_WITH_AS(validateShaderInterface("debug", embeddedSpirv("debug.vert"), embeddedSpirv("debug.frag"), expected),
                         doctest::Contains((std::to_string(sizeof(FrameUniforms)) + " bytes").c_str()), std::runtime_error);
}

TEST_CASE("the ambient occlusion's shaders fit what AoPass gives them, and a wrong size of push constants is caught")
{
    ShaderInterface depth;
    depth.vertexInputs = {{0, 3}, {1, 3}, {4, 4}, {5, 4}, {6, 4}, {7, 4}, {8, 4}}; // position, normal, the columns of the model matrix and the fade
    depth.bindings = {{0, 0, Rhi::BindingType::UniformBuffer, Rhi::ShaderStage::Vertex | Rhi::ShaderStage::Fragment, sizeof(FrameUniforms)}};
    depth.pushConstantSize = sizeof(float); // the reflectivity of the material of each draw
    CHECK_NOTHROW(validateShaderInterface("aonormal", embeddedSpirv("aonormal.vert"), embeddedSpirv("aonormal.frag"), depth));

    // The same with the velocity: the matrix of the last frame as well, and the fade after it.
    depth.vertexInputs = {{0, 3}, {1, 3}, {4, 4}, {5, 4}, {6, 4}, {7, 4}, {8, 4}, {9, 4}, {10, 4}, {11, 4}, {12, 4}};
    CHECK_NOTHROW(validateShaderInterface("aovelocity", embeddedSpirv("aovelocity.vert"), embeddedSpirv("aovelocity.frag"), depth));
    depth.vertexInputs = {{0, 3}, {1, 3}, {4, 4}, {5, 4}, {6, 4}, {7, 4}, {8, 4}};
    CHECK_THROWS_AS(validateShaderInterface("aovelocity", embeddedSpirv("aovelocity.vert"), embeddedSpirv("aovelocity.frag"), depth), std::runtime_error); // it reads the last frame's matrix

    ShaderInterface occlusion;
    occlusion.bindings = {{0, 0, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment, 0}};
    occlusion.pushConstantSize = 16;
    CHECK_NOTHROW(validateShaderInterface("ao", embeddedSpirv("ao.vert"), embeddedSpirv("ao.frag"), occlusion));
    occlusion.pushConstantSize = 8;
    CHECK_THROWS_AS(validateShaderInterface("ao", embeddedSpirv("ao.vert"), embeddedSpirv("ao.frag"), occlusion), std::runtime_error);

    ShaderInterface blur;
    blur.bindings = {{0, 0, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment, 0}, {0, 1, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment, 0}};
    CHECK_NOTHROW(validateShaderInterface("aoblur", embeddedSpirv("aoblur.vert"), embeddedSpirv("aoblur.frag"), blur));
}

TEST_CASE("the reflections' shader and the tone mapping with its three images fit what the passes give them")
{
    ShaderInterface reflections;
    reflections.bindings = {{0, 0, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment, 0}, {0, 1, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment, 0}};
    reflections.pushConstantSize = 16;
    CHECK_NOTHROW(validateShaderInterface("ssr", embeddedSpirv("ssr.vert"), embeddedSpirv("ssr.frag"), reflections));
    reflections.pushConstantSize = 12;
    CHECK_THROWS_AS(validateShaderInterface("ssr", embeddedSpirv("ssr.vert"), embeddedSpirv("ssr.frag"), reflections), std::runtime_error);

    ShaderInterface tone;
    tone.bindings = {{0, 0, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment, 0},
                     {0, 1, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment, 0},
                     {0, 2, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment, 0}};
    tone.pushConstantSize = 48;
    CHECK_NOTHROW(validateShaderInterface("tonemap", embeddedSpirv("tonemap.vert"), embeddedSpirv("tonemap.frag"), tone));
}

TEST_CASE("the depth of field's shader fits what DofPass gives it")
{
    ShaderInterface blur;
    blur.bindings = {{0, 0, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment, 0}, {0, 1, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment, 0}};
    blur.pushConstantSize = 16;
    CHECK_NOTHROW(validateShaderInterface("dof", embeddedSpirv("dof.vert"), embeddedSpirv("dof.frag"), blur));
    blur.pushConstantSize = 8;
    CHECK_THROWS_AS(validateShaderInterface("dof", embeddedSpirv("dof.vert"), embeddedSpirv("dof.frag"), blur), std::runtime_error);
}

TEST_CASE("the global illumination shaders match the interfaces their passes declare")
{
    const auto textures = [](uint32_t count) {
        ShaderInterface interface;
        for (uint32_t i = 0; i < count; ++i) interface.bindings.push_back({0, i, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment, 0});
        return interface;
    };
    ShaderInterface trace = textures(3);
    trace.pushConstantSize = 32;
    CHECK_NOTHROW(validateShaderInterface("ssgitrace", embeddedSpirv("ssgitrace.vert"), embeddedSpirv("ssgitrace.frag"), trace));
    trace.pushConstantSize = 16;
    CHECK_THROWS_AS(validateShaderInterface("ssgitrace", embeddedSpirv("ssgitrace.vert"), embeddedSpirv("ssgitrace.frag"), trace), std::runtime_error);
    ShaderInterface temporal = textures(4);
    temporal.pushConstantSize = 80;
    CHECK_NOTHROW(validateShaderInterface("ssgitemporal", embeddedSpirv("ssgitemporal.vert"), embeddedSpirv("ssgitemporal.frag"), temporal));
    CHECK_NOTHROW(validateShaderInterface("ssgiblur", embeddedSpirv("ssgiblur.vert"), embeddedSpirv("ssgiblur.frag"), textures(2)));
}

TEST_CASE("the motion blur shader matches the interface its pass declares")
{
    ShaderInterface blur;
    blur.bindings = {{0, 0, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment, 0}, {0, 1, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment, 0}, {0, 2, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment, 0}};
    blur.pushConstantSize = 80;
    CHECK_NOTHROW(validateShaderInterface("motionblur", embeddedSpirv("motionblur.vert"), embeddedSpirv("motionblur.frag"), blur));
    blur.pushConstantSize = 16;
    CHECK_THROWS_AS(validateShaderInterface("motionblur", embeddedSpirv("motionblur.vert"), embeddedSpirv("motionblur.frag"), blur), std::runtime_error);
}

TEST_CASE("the temporal anti-aliasing shaders match the interfaces their passes declare")
{
    ShaderInterface blend;
    blend.bindings = {{0, 0, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment, 0}, {0, 1, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment, 0}, {0, 2, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment, 0}, {0, 3, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment, 0}};
    blend.pushConstantSize = 80;
    CHECK_NOTHROW(validateShaderInterface("taa", embeddedSpirv("taa.vert"), embeddedSpirv("taa.frag"), blend));
    blend.pushConstantSize = 64;
    CHECK_THROWS_AS(validateShaderInterface("taa", embeddedSpirv("taa.vert"), embeddedSpirv("taa.frag"), blend), std::runtime_error);
    ShaderInterface copy;
    copy.bindings = {{0, 0, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment, 0}};
    CHECK_NOTHROW(validateShaderInterface("taacopy", embeddedSpirv("taacopy.vert"), embeddedSpirv("taacopy.frag"), copy));
}

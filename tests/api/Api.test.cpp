// Tests of the public API: Api. Written as a user of Lens would write them: public headers and the shared library only.
#include <doctest/doctest.h>

#include <string>
#include <lens/lens.hpp>
#include "fixtures/ApiHelpers.hpp"

using namespace Lens;
using namespace LensTest;

TEST_CASE("the library reports its version")
{
    const std::string expected = std::to_string(LENS_VERSION_MAJOR) + "." + std::to_string(LENS_VERSION_MINOR) + "." + std::to_string(LENS_VERSION_PATCH);
    CHECK(std::string(version()) == expected);
}

TEST_CASE("failures come back as return values with a message, never as exceptions")
{
    auto engine = makeNullEngine();
    const ModelHandle missing = engine->assets().loadModel("/definitely/not/there.gltf");
    CHECK_FALSE(missing.valid());
    CHECK(std::string(lastError()).find("there.gltf") != std::string::npos);

    CHECK(engine->scene().loadFile("/no/such/scene.json") < 0);
    CHECK(std::string(lastError()).find("scene.json") != std::string::npos);

    CHECK_FALSE(engine->scene().attach(engine->scene().createEntity("A"), "Dance"));
    CHECK(std::string(lastError()).find("Dance") != std::string::npos);

    uint8_t tiny[4];
    CHECK_FALSE(engine->renderToImage({64, 64}, tiny, sizeof(tiny))); // the buffer is too small
}

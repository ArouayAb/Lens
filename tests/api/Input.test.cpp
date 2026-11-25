// Tests of the public API: Input. Written as a user of Lens would write them: public headers and the shared library only.
#include <doctest/doctest.h>

#include <lens/lens.hpp>
#include "ApiHelpers.hpp"

using namespace Lens;
using namespace LensTest;

TEST_CASE("input events sent through the sink are seen by scripts and by the user")
{
    auto engine = makeNullEngine();
    InputSink& sink = engine->inputSink();
    sink.keyEvent(Key::W, true);
    CHECK(engine->input().isDown(Key::W));
    CHECK(engine->input().wasPressed(Key::W));

    REQUIRE(engine->beginFrame());
    engine->endFrame(); // the end of the frame clears what only lasts one frame
    CHECK(engine->input().isDown(Key::W));
    CHECK_FALSE(engine->input().wasPressed(Key::W));
}

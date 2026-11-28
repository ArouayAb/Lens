// Tests of Bootstrap: the parts of an engine are made, connected and limited to what the machine does. Headless, on the null backend: the
// window and the GPU have their own tests.
#include <doctest/doctest.h>

#include <stdexcept>
#include "engine/runtime/Bootstrap.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    EngineConfig headless()
    {
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Null;
        return config;
    }

} // namespace

TEST_CASE("a headless engine on the null backend has every part except the window, the target and the renderer")
{
    const Subsystems parts = bootstrap(headless());
    CHECK(parts.input != nullptr);
    CHECK(parts.window == nullptr);
    CHECK(parts.device != nullptr);
    CHECK(parts.backend == Backend::Null);
    CHECK(parts.target == nullptr);
    CHECK(parts.renderer == nullptr);
    CHECK(parts.settings != nullptr);
    CHECK(parts.assets != nullptr);
    CHECK(parts.entityTypes != nullptr);
    CHECK(parts.scene != nullptr);
    CHECK(parts.stats != nullptr);
    CHECK(parts.tools != nullptr);
    CHECK(parts.frame != nullptr);
}

TEST_CASE("the built-in entity types are registered, and the scene can use them")
{
    const Subsystems parts = bootstrap(headless());
    CHECK(parts.entityTypes->has("Spin"));
    CHECK(parts.entityTypes->has("Orbit"));
    CHECK(parts.entityTypes->has("FlyCamera"));
}

TEST_CASE("the settings are limited to the machine before anything uses them")
{
    EngineConfig config = headless();
    config.settings.graphics.anisotropy = 64.0f;
    config.settings.graphics.vsync = VsyncMode::Off; // nothing to pace without a window
    const Subsystems parts = bootstrap(config);
    CHECK(parts.settings->current().graphics.anisotropy == 16.0f);
    CHECK(parts.settings->current().graphics.vsync == VsyncMode::On);
}

TEST_CASE("the frame loop gets the fixed time of the configuration")
{
    EngineConfig config = headless();
    config.clock.fixed = true;
    config.clock.fixedTime = 3.5;
    const Subsystems parts = bootstrap(config);
    parts.frame->advance();
    CHECK(parts.frame->time() == 3.5);
}

TEST_CASE("the developer tools start in step with the settings: debug drawing follows the developer switch")
{
    EngineConfig config = headless();
    config.settings.developer.enabled = true;
    const Subsystems parts = bootstrap(config);
    CHECK(parts.tools->debug().enabled());

    const Subsystems quiet = bootstrap(headless());
    CHECK_FALSE(quiet.tools->debug().enabled());
}

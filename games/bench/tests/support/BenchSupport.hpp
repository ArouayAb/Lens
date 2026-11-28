#pragma once

// Helpers of the benchmark's tests: an engine with no window that draws nothing.

#include <doctest/doctest.h>
#include <lens/lens.hpp>

namespace BenchTest {

    inline Lens::Ptr<Lens::Engine> makeEngine()
    {
        Lens::EngineConfig config;
        config.headless = true;
        config.device.backend = Lens::Backend::Null;
        config.settingsFile = "";
        config.settings.developer.enabled = true;
        config.settings.developer.profiler = true;
        return Lens::Engine::create(config);
    }

    // One frame of the engine, as the loop makes it.
    inline bool frame(Lens::Engine& engine)
    {
        if (!engine.beginFrame()) return false;
        engine.endFrame();
        return true;
    }

} // namespace BenchTest

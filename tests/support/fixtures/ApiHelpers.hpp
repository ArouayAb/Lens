#pragma once

// Helpers of the tests that use Lens only through its public API: an engine on the null backend, scene files written to the
// temporary folder, an entity that counts, and the demo scene drawn on a real GPU.

#include <string>
#include <lens/lens.hpp>
#include "compare/Pixels.hpp"
#include "data/TestResources.hpp"

namespace LensTest {

    using namespace Lens;

    inline Ptr<Engine> makeNullEngine(double fixedTime = 0.0)
    {
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Null;
        config.clock.fixed = true;
        config.clock.fixedTime = fixedTime;
        return Engine::create(config);
    }

    // Writes a scene file (any text) into the temporary folder under a name no other test uses, and returns its path.
    inline std::filesystem::path writeScene(const std::string& name, const std::string& json)
    {
        return writeTempFile(name, json);
    }

    // Counts how often it is called, so the tests can check the order and the frequency.
    class Counter final : public Entity {
    public:
        Counter(int* starts, int* updates) : starts_(starts), updates_(updates) {}
        void onStart() override { ++*starts_; }
        void onUpdate() override { ++*updates_; }

    private:
        int* starts_;
        int* updates_;
    };

    // Draws the demo scene headlessly on Vulkan. Returns an empty image when there is no GPU.
    inline std::vector<uint8_t> renderDemo(double time, int width = 320, int height = 180)
    {
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Vulkan;
        config.settings.graphics.toneMapper = ToneMapper::Linear; // these tests compare exact light values, which a curve would change
        config.settings.graphics.shadows = ShadowQuality::Off; // these tests are about the picture's shape and time, not about where shadows fall
        config.clock.fixed = true;
        config.clock.fixedTime = time;
        Engine* raw = createEngine(config);
        if (raw == nullptr) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", lastError());
            return {};
        }
        Ptr<Engine> engine(raw);
        REQUIRE(engine->scene().loadFile(demoScene) == 5);
        REQUIRE(engine->beginFrame()); // runs the entities at the fixed time
        return engine->renderToImage({width, height});
    }

} // namespace LensTest

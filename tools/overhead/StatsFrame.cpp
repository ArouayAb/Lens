#include "overhead/Scenario.hpp"

#include "backends/DeviceFactory.hpp"
#include "engine/tools/StatsRecorder.hpp"
#include "engine/telemetry/Telemetry.hpp"

using namespace Lens::Internal;

namespace Overhead {

    // --- stats-frame: what the statistics cost a frame (#176): a frame that records them against one that only counts it ---

    FrameFigures sampleFigures()
    {
        FrameFigures figures;
        figures.drawn.drawCalls = 400;
        figures.drawn.triangles = 120000;
        figures.drawn.acquireMs = 1.0;
        figures.drawn.recordMs = 0.3;
        figures.drawn.presentMs = 0.2;
        constexpr const char* passNames[] = {"Shadows", "Scene", "Tone mapping", "Overlay"};
        for (const char* name : passNames) {
            RenderStats::Pass& pass = figures.drawn.passes[figures.drawn.passCount++];
            pass.name = name; // a string literal: the pass keeps the pointer
            pass.count = {100, 30000, 120, 100};
        }
        figures.entities = 1000;
        figures.meshes = 40;
        figures.materials = 12;
        return figures;
    }

    Scenario statsFrameScenario()
    {
        struct State {
            std::unique_ptr<Lens::Rhi::Device> device = Lens::Backends::createDevice(Lens::Rhi::BackendKind::Null, {});
            Telemetry core;
            StatsRecorder recorder{*device, core};
            FrameFigures figures = sampleFigures();
            void frames(size_t count, bool collect)
            {
                for (size_t frame = 0; frame < count; ++frame) {
                    core.beginFrame(frame);
                    frameWork();
                    recorder.addFrameTime(16.0);
                    recorder.frameFinished(collect, figures);
                    core.endFrame();
                }
            }
        };
        auto state = std::make_shared<State>();
        State* s = state.get();
        return {{{"collect", [s](size_t n) { s->frames(n, false); }, [s](size_t n) { s->frames(n, true); }}}, state};
    }

} // Overhead

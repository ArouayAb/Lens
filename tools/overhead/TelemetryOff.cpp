#include "overhead/Scenario.hpp"

#include <cstddef>
#include "engine/telemetry/Telemetry.hpp"

using namespace Lens::Internal;

namespace Overhead {

    // --- telemetry-off: what the topics of the telemetry core cost while they are Off ---

    constexpr size_t topicsPerFrame = 100;     // topics tested in a frame
    constexpr size_t framesBeforeSwitchOff = 200;

    struct TopicSet {
        Telemetry telemetry;
        std::vector<Topic*> topics;
        TopicSet()
        {
            for (size_t i = 0; i < topicsPerFrame; ++i) topics.push_back(&telemetry.topics().add({"bench.t" + std::to_string(i), SignalKind::Metric, "bench", TelemetryMode::Watch, false}));
        }
        void frames(size_t count, bool emit)
        {
            for (size_t frame = 0; frame < count; ++frame) {
                telemetry.beginFrame(frame);
                frameWork();
                if (emit) {
                    for (Topic* topic : topics) LENS_METRIC(*topic, 1.0);
                }
                telemetry.endFrame();
            }
        }
    };

    // Off against no topics at all, and a topic set that was Watch for a while and is Off again against one that never was.
    Scenario telemetryOffScenario()
    {
        struct State {
            TopicSet bare, never, restored;
        };
        auto state = std::make_shared<State>();
        state->restored.telemetry.setMode(TelemetryMode::Watch);
        state->restored.frames(framesBeforeSwitchOff, true);
        state->restored.telemetry.setMode(TelemetryMode::Off);
        state->restored.frames(1, true);
        State* s = state.get();
        return {{{"off", [s](size_t n) { s->bare.frames(n, false); }, [s](size_t n) { s->never.frames(n, true); }},
                 {"restored", [s](size_t n) { s->never.frames(n, true); }, [s](size_t n) { s->restored.frames(n, true); }}},
                state};
    }

} // Overhead

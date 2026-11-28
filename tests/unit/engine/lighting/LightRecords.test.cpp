// Tests of LightRecords: what the engine tells about its choice of lights, as records that can be read back frame by frame, and the metrics that say how close the choice was.
#include <doctest/doctest.h>

#include <algorithm>
#include <map>
#include <set>
#include <vector>
#include "engine/assets/AssetsImpl.hpp"
#include "engine/lighting/LightRecords.hpp"
#include "engine/scene/EntitySystem.hpp"
#include "fixtures/SceneHelpers.hpp"
#include "rhi/null/NullDevice.hpp"
#include "util/diagnostics/AllocationCounter.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;

namespace {

    struct World {
        Rhi::Null::NullDevice device;
        AssetsImpl assets{device};
        EntityTypeRegistry registry;
        SceneImpl scene{assets, registry};
        Telemetry core;
        LightTopics topics = registerLightTopics(core);
        std::vector<LightCandidate> scratch;

        // 200 equal lamps along a street, one every two metres.
        World()
        {
            for (int i = 0; i < 200; ++i) addPointLight(scene, {static_cast<float>(i) * 2.0f, 3.0f, 0.0f}, PointLight{Color{1.0f, 1.0f, 1.0f}, 2.0f, 6.0f});
        }

        // One frame of the engine's choice with the camera at x.
        void frame(uint64_t number, float cameraX)
        {
            core.beginFrame(number);
            const FrameLights lights = gatherLights(scene, Vec3{cameraX, 1.0f, 0.0f}, scratch);
            recordLightSelection(topics, scratch, lights.pointLightCount);
            core.endFrame();
        }

        // What the record topic of `name` stored in the frame last finished: the subjects by change.
        std::map<RecordChange, std::set<uint64_t>> stored(const char* name)
        {
            std::map<RecordChange, std::set<uint64_t>> result;
            const FrameStore::FrameView view = core.store().frameAt(core.store().frameCount() - 1);
            const uint32_t id = core.topics().find(name)->id();
            for (size_t i = 0; i < view.size(); ++i) {
                if (view[i].topic == id && view[i].kind == SignalKind::Record) result[view[i].change].insert(view[i].record.subject);
            }
            return result;
        }
        double metric(const char* name)
        {
            const FrameStore::FrameView view = core.store().frameAt(core.store().frameCount() - 1);
            const uint32_t id = core.topics().find(name)->id();
            for (size_t i = 0; i < view.size(); ++i) {
                if (view[i].topic == id && view[i].kind == SignalKind::Metric) return view[i].first;
            }
            return -1.0;
        }
    };

} // namespace

TEST_CASE("the light topics are made with their names, kinds and levels")
{
    World w;
    CHECK(w.core.topics().find("lights.kept")->kind() == SignalKind::Record);
    CHECK(w.core.topics().find("lights.kept")->level() == TelemetryMode::Watch);
    CHECK(w.core.topics().find("lights.dropped")->level() == TelemetryMode::Deep);
    CHECK(w.core.topics().find("lights.candidates")->kind() == SignalKind::Metric);
    CHECK_THROWS_AS(static_cast<void>(registerLightTopics(w.core)), std::invalid_argument); // made twice: refused
}

TEST_CASE("with the topics Off nothing is stored and nothing is worked out")
{
    World w;
    w.frame(1, 0.0f);
    CHECK(w.core.store().frameAt(0).size() == 0);
}

TEST_CASE("on a scene of 200 lights the trace says exactly which lights entered and left the 128 between two frames")
{
    World w;
    w.core.setMode(TelemetryMode::Watch);
    w.frame(1, 0.0f); // the camera at the start of the street: the nearest 128 are the first 128 lamps
    const auto first = w.stored("lights.kept");
    REQUIRE(first.at(RecordChange::Entered).size() == maxPointLights);
    CHECK(w.metric("lights.candidates") == 200.0);
    CHECK(w.metric("lights.keptCount") == 128.0);

    // The camera moves 200 metres along the street, to lamp 100: the nearest 128 are now lamps 36 to 163.
    w.frame(2, 200.0f);
    const auto second = w.stored("lights.kept");
    std::set<uint64_t> expectedKept;
    for (const LightCandidate& candidate : std::vector<LightCandidate>(w.scratch.begin(), w.scratch.begin() + 128)) expectedKept.insert(candidate.entity);
    std::set<uint64_t> before = first.at(RecordChange::Entered);
    std::set<uint64_t> entered, left;
    std::set_difference(expectedKept.begin(), expectedKept.end(), before.begin(), before.end(), std::inserter(entered, entered.begin()));
    std::set_difference(before.begin(), before.end(), expectedKept.begin(), expectedKept.end(), std::inserter(left, left.begin()));
    REQUIRE(entered.size() == 36);
    CHECK(second.at(RecordChange::Entered) == entered);
    CHECK(second.at(RecordChange::Left) == left);
    CHECK(entered.size() == left.size()); // the kept set stays 128
}

TEST_CASE("a light that moves in the order is a change, and a camera that does not move stores nothing")
{
    World w;
    w.core.setMode(TelemetryMode::Watch);
    w.frame(1, 0.0f);
    w.frame(2, 0.0f);
    CHECK(w.core.store().frameAt(w.core.store().frameCount() - 1).size() == 4 + 0); // only the four metrics: nothing changed
    w.frame(3, 3.0f); // between two lamps: the one behind is now farther than the one ahead of it
    const auto moved = w.stored("lights.kept");
    CHECK_FALSE(moved.empty()); // the order changed a little
}

TEST_CASE("the metrics say how close the choice was: the least important kept light and the most important dropped one")
{
    World w;
    w.core.setMode(TelemetryMode::Watch);
    w.frame(1, 100.0f);
    const double keptMin = w.metric("lights.keptImportanceMin");
    const double droppedMax = w.metric("lights.droppedImportanceMax");
    CHECK(keptMin > 0.0);
    CHECK(droppedMax > 0.0);
    CHECK(keptMin >= droppedMax); // the rule: the kept ones are the most important
    double mostImportantDropped = 0.0;
    for (size_t i = 128; i < w.scratch.size(); ++i) mostImportantDropped = std::max(mostImportantDropped, static_cast<double>(w.scratch[i].importance));
    CHECK(droppedMax == mostImportantDropped); // the one that was read without a pass is the most important of those left out
}

TEST_CASE("in Deep the dropped lights are stored with their importance and distance, and not before")
{
    World w;
    w.core.setMode(TelemetryMode::Watch);
    w.frame(1, 0.0f);
    CHECK(w.stored("lights.dropped").empty());
    w.core.setMode(TelemetryMode::Deep);
    w.frame(2, 0.0f);
    const auto dropped = w.stored("lights.dropped");
    REQUIRE(dropped.count(RecordChange::Entered) == 1);
    CHECK(dropped.at(RecordChange::Entered).size() == 72); // 200 lights, 128 kept
}

TEST_CASE("choosing the lights with the topics on allocates nothing once the frames have run")
{
    World w;
    w.core.setMode(TelemetryMode::Deep);
    for (uint64_t frame = 1; frame <= 3; ++frame) w.frame(frame, static_cast<float>(frame));
    if (!allocationsAreCounted()) return;
    const AllocationTotals before = allocationTotals();
    for (uint64_t frame = 4; frame < 60; ++frame) w.frame(frame, static_cast<float>(frame % 9));
    CHECK(allocationTotals().allocations == before.allocations);
}

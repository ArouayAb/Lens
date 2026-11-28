// Tests of SceneRecords: what the scene pass tells about its choices (what is in view and the level of detail of each thing), and that a topic that is Off tells nothing.
#include <doctest/doctest.h>

#include <map>
#include "engine/passes/SceneRecords.hpp"
#include "util/diagnostics/AllocationCounter.hpp"

using namespace Lens::Internal;

namespace {

    struct Fixture {
        Telemetry core;
        SceneTopics topics = registerSceneTopics(core);

        // One frame in which the things 1 to `count` are in view, at the level of detail `level`.
        void frame(uint64_t number, uint32_t count, size_t level, float weight = 0.0f)
        {
            core.beginFrame(number);
            for (uint32_t entity = 1; entity <= count; ++entity) recordSceneChoice(topics, entity, LodChoice{level, weight > 0.0f ? level + 1 : level, weight});
            core.endFrame();
        }
        std::map<std::string, std::map<RecordChange, size_t>> lastFrame()
        {
            std::map<std::string, std::map<RecordChange, size_t>> counts;
            const FrameStore::FrameView view = core.store().frameAt(core.store().frameCount() - 1);
            for (size_t i = 0; i < view.size(); ++i) ++counts[core.topics().at(view[i].topic).name()][view[i].change];
            return counts;
        }
    };

} // namespace

TEST_CASE("the two topics are records of the Deep level, with names a client reads")
{
    Fixture f;
    CHECK(f.topics.cull->name() == "cull.drawn");
    CHECK(f.topics.lod->name() == "lod.level");
    CHECK(f.topics.cull->kind() == SignalKind::Record);
    CHECK(f.topics.cull->level() == TelemetryMode::Deep);
    CHECK(f.topics.lod->level() == TelemetryMode::Deep);
    CHECK_THROWS_AS(static_cast<void>(registerSceneTopics(f.core)), std::invalid_argument); // made twice: refused
}

TEST_CASE("with the topics Off nothing is stored, and in Watch they are still Off: they are Deep")
{
    Fixture f;
    f.frame(1, 50, 0);
    CHECK(f.core.store().frameAt(0).size() == 0);
    f.core.setMode(TelemetryMode::Watch);
    f.frame(2, 50, 0);
    CHECK(f.core.store().frameAt(1).size() == 0);
}

TEST_CASE("in Deep the things in view enter once, and the level of each is told with its fade")
{
    Fixture f;
    f.core.setMode(TelemetryMode::Deep);
    f.frame(1, 3, 2);
    const auto first = f.lastFrame();
    CHECK(first.at("cull.drawn").at(RecordChange::Entered) == 3);
    CHECK(first.at("lod.level").at(RecordChange::Entered) == 3);
    f.frame(2, 3, 2); // nothing changed: nothing is stored
    CHECK(f.core.store().frameAt(f.core.store().frameCount() - 1).size() == 0);
    f.frame(3, 3, 2, 0.5f); // a fade begins: the level of detail changes, what is in view does not
    const auto fading = f.lastFrame();
    CHECK(fading.at("lod.level").at(RecordChange::Changed) == 3);
    CHECK(fading.count("cull.drawn") == 0);
}

TEST_CASE("a thing that leaves the view is told as leaving, and the values of a level are the level, the next one and the weight")
{
    Fixture f;
    f.core.setMode(TelemetryMode::Deep);
    f.frame(1, 4, 1);
    f.frame(2, 3, 1);
    const auto counts = f.lastFrame();
    CHECK(counts.at("cull.drawn").at(RecordChange::Left) == 1);
    CHECK(counts.at("lod.level").at(RecordChange::Left) == 1);

    f.frame(3, 1, 1, 0.25f);
    const FrameStore::FrameView view = f.core.store().frameAt(f.core.store().frameCount() - 1);
    bool found = false;
    for (size_t i = 0; i < view.size(); ++i) {
        if (view[i].topic == f.topics.lod->id() && view[i].change == RecordChange::Changed) {
            found = true;
            CHECK(view[i].record.values[0] == 1.0f);
            CHECK(view[i].record.values[1] == 2.0f);
            CHECK(view[i].record.values[2] == 0.25f);
        }
    }
    CHECK(found);
}

TEST_CASE("telling the choices of a frame allocates nothing once the frames have run")
{
    Fixture f;
    f.core.setMode(TelemetryMode::Deep);
    for (uint64_t frame = 1; frame <= 3; ++frame) f.frame(frame, 200, frame);
    if (!allocationsAreCounted()) return;
    const AllocationTotals before = allocationTotals();
    for (uint64_t frame = 4; frame < 40; ++frame) f.frame(frame, 200, frame % 3);
    CHECK(allocationTotals().allocations == before.allocations);
}

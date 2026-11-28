// Tests of StatTopics: every statistic has a metric topic that is on from the start, a value comes back where it belongs, the passes and GPU parts get topics by name, and what is not the statistics' is ignored.
#include <doctest/doctest.h>

#include <set>
#include <string>
#include "engine/stats/StatTopics.hpp"
#include "util/diagnostics/AllocationCounter.hpp"

using namespace Lens;
using namespace Lens::Internal;

TEST_CASE("every statistic has a metric topic of its own, named once, that is on from the start")
{
    Telemetry core;
    StatTopics topics(core);
    std::set<std::string> names;
    for (size_t i = 0; i < static_cast<size_t>(Stat::Count); ++i) {
        const StatEntry& entry = statEntry(static_cast<Stat>(i));
        const Topic* topic = core.topics().find(entry.name);
        REQUIRE(topic != nullptr);
        CHECK(topic->kind() == SignalKind::Metric);
        CHECK(topic->owner() == "stats");
        CHECK(topic->on()); // pinned to Armed: the engine's mode does not matter
        CHECK(names.insert(entry.name).second);
        CHECK(topics.roleOf(topic->id()).kind == StatRole::Kind::Scalar);
        CHECK(topics.roleOf(topic->id()).index == i);
    }
    CHECK(core.topics().find("frame.time") != nullptr);
}

TEST_CASE("each scalar goes to its own field of the struct, and the others are left alone")
{
    EngineStats stats;
    for (size_t i = 0; i < static_cast<size_t>(Stat::Count); ++i) statEntry(static_cast<Stat>(i)).apply(stats, 5.0);
    CHECK(stats.stages.events == 5.0);
    CHECK(stats.stages.present == 5.0);
    CHECK(stats.drawCalls == 5);
    CHECK(stats.triangles == 5);
    CHECK(stats.entities == 5);
    CHECK(stats.memory.process == 5);
    CHECK(stats.physics.threads == 5);
    CHECK(stats.allocations.counted);
    CHECK(stats.allocations.bytes == 5);
    CHECK(stats.cpuLoad == 5.0);
    CHECK(stats.frame == 0); // not a scalar of this table
    CHECK(stats.passCount == 0);
    EngineStats off;
    statEntry(Stat::AllocationsCounted).apply(off, 0.0);
    CHECK_FALSE(off.allocations.counted);
}

TEST_CASE("a topic that is not the statistics' has no role")
{
    Telemetry core;
    StatTopics topics(core);
    Topic& other = core.topics().add({"other.thing", SignalKind::Metric, "test", TelemetryMode::Watch, false});
    CHECK(topics.roleOf(other.id()).kind == StatRole::Kind::None);
    CHECK(topics.roleOf(99999).kind == StatRole::Kind::None);
}

TEST_CASE("a pass and a GPU part get their topics the first time their name is seen, and the name is cut to what the struct keeps")
{
    Telemetry core;
    StatTopics topics(core);
    const size_t fixed = core.topics().size();
    core.beginFrame(0);
    topics.pass("Shadows", 1, 2, 3, 4);
    topics.pass("Shadows", 1, 2, 3, 4);
    topics.gpuPass("Frame", 1.5);
    topics.gpuPass("A name that is much longer than the room that is kept for it", 2.5);
    core.endFrame();
    CHECK(core.topics().size() == fixed + 4 + 1 + 1);
    CHECK(core.topics().find("pass.Shadows.drawCalls") != nullptr);
    CHECK(core.topics().find("gpu.Frame") != nullptr);
    CHECK(core.topics().find("gpu.A name that is much lon") != nullptr);
    CHECK(topics.roleOf(core.topics().find("pass.Shadows.entitiesDrawn")->id()).kind == StatRole::Kind::PassDrawn);
    CHECK(std::string(topics.passName(0)) == "Shadows");
}

TEST_CASE("more different pass names than the limit are not recorded, and the ones there still work")
{
    Telemetry core;
    StatTopics topics(core);
    core.beginFrame(0);
    for (size_t i = 0; i < StatTopics::maxSeries + 4; ++i) {
        topics.pass(("P" + std::to_string(i)).c_str(), 1, 1, 1, 1);
    }
    core.endFrame();
    CHECK(core.topics().find("pass.P0.drawCalls") != nullptr);
    CHECK(core.topics().find("pass.P" + std::to_string(StatTopics::maxSeries) + ".drawCalls") == nullptr);
}

TEST_CASE("emitting a statistic outside a frame stores nothing and does not fail")
{
    Telemetry core;
    StatTopics topics(core);
    topics.emit(Stat::DrawCalls, 3);
    topics.frameTime(16.0);
    CHECK(core.store().frameCount() == 0);
    CHECK(core.store().droppedSignals() == 2);
}

TEST_CASE("emitting every statistic of a frame allocates nothing once the names have been seen")
{
    Telemetry core;
    StatTopics topics(core);
    const auto frame = [&](uint64_t number) {
        core.beginFrame(number);
        for (size_t i = 0; i < static_cast<size_t>(Stat::Count); ++i) topics.emit(static_cast<Stat>(i), 1.0);
        topics.frameTime(16.0);
        topics.pass("Scene", 1, 1, 1, 1);
        topics.gpuPass("Frame", 1.0);
        core.endFrame();
    };
    frame(0);
    if (!allocationsAreCounted()) return;
    const AllocationTotals before = allocationTotals();
    for (uint64_t i = 1; i < 200; ++i) frame(i);
    CHECK(allocationTotals().allocations == before.allocations);
}

TEST_CASE("a pass the core has only room for part of is recorded as far as it fits, and not tried again every frame")
{
    Telemetry core;
    StatTopics topics(core);
    while (core.topics().size() < TopicRegistry::maxTopics - 2) core.topics().add({"filler." + std::to_string(core.topics().size()), SignalKind::Metric, "test", TelemetryMode::Watch, false});
    core.beginFrame(0);
    for (int frame = 0; frame < 3; ++frame) {
        topics.pass("Late", 1, 2, 3, 4); // needs four topics, two fit
        topics.gpuPass("Frame", 1.0);    // none left
    }
    CHECK(core.store().currentFrame().size() == 6); // the two numbers of the pass that have a topic, three times
    core.endFrame();
    CHECK(core.topics().size() == TopicRegistry::maxTopics);
    CHECK(core.topics().find("pass.Late.drawCalls") != nullptr);
    CHECK(core.topics().find("pass.Late.entitiesSeen") == nullptr);
    CHECK(core.topics().find("gpu.Frame") == nullptr);
}

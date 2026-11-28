#include "engine/stats/StatTopics.hpp"

#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <string_view>
#include "util/diagnostics/Log.hpp"

namespace Lens::Internal {

    namespace {

        constexpr const char* statsOwner = "stats";
        constexpr size_t seriesNameLength = sizeof(PassStats::name) - 1; // what a pass or a GPU part keeps of its name in EngineStats
        static_assert(sizeof(PassStats::name) == sizeof(GpuPassTime::name), "a pass and a GPU part keep the same length of name");

        // One line for each Stat, in the order of the enum: its topic and where its value goes.
        constexpr StatEntry statTable[] = {
            {"stage.events", unitMilliseconds, [](EngineStats& s, double v) { s.stages.events = v; }},
            {"stage.entities", unitMilliseconds, [](EngineStats& s, double v) { s.stages.entities = v; }},
            {"stage.acquire", unitMilliseconds, [](EngineStats& s, double v) { s.stages.acquire = v; }},
            {"stage.record", unitMilliseconds, [](EngineStats& s, double v) { s.stages.record = v; }},
            {"stage.present", unitMilliseconds, [](EngineStats& s, double v) { s.stages.present = v; }},
            {"draw.calls", "", [](EngineStats& s, double v) { s.drawCalls = static_cast<uint32_t>(v); }},
            {"draw.triangles", "", [](EngineStats& s, double v) { s.triangles = static_cast<uint64_t>(v); }},
            {"count.entities", "", [](EngineStats& s, double v) { s.entities = static_cast<uint32_t>(v); }},
            {"count.meshes", "", [](EngineStats& s, double v) { s.meshes = static_cast<uint32_t>(v); }},
            {"count.materials", "", [](EngineStats& s, double v) { s.materials = static_cast<uint32_t>(v); }},
            {"memory.gpuUsed", unitBytes, [](EngineStats& s, double v) { s.memory.gpuUsed = static_cast<uint64_t>(v); }},
            {"memory.gpuBudget", unitBytes, [](EngineStats& s, double v) { s.memory.gpuBudget = static_cast<uint64_t>(v); }},
            {"memory.meshBytes", unitBytes, [](EngineStats& s, double v) { s.memory.meshBytes = static_cast<uint64_t>(v); }},
            {"memory.textureBytes", unitBytes, [](EngineStats& s, double v) { s.memory.textureBytes = static_cast<uint64_t>(v); }},
            {"memory.process", unitBytes, [](EngineStats& s, double v) { s.memory.process = static_cast<uint64_t>(v); }},
            {"physics.bodies", "", [](EngineStats& s, double v) { s.physics.bodies = static_cast<uint32_t>(v); }},
            {"physics.awakeBodies", "", [](EngineStats& s, double v) { s.physics.awakeBodies = static_cast<uint32_t>(v); }},
            {"physics.steps", "", [](EngineStats& s, double v) { s.physics.steps = static_cast<uint32_t>(v); }},
            {"physics.stepMs", unitMilliseconds, [](EngineStats& s, double v) { s.physics.stepMs = v; }},
            {"physics.threads", "", [](EngineStats& s, double v) { s.physics.threads = static_cast<uint32_t>(v); }},
            {"alloc.counted", "", [](EngineStats& s, double v) { s.allocations.counted = v != 0.0; }},
            {"alloc.allocations", "", [](EngineStats& s, double v) { s.allocations.allocations = static_cast<uint64_t>(v); }},
            {"alloc.bytes", unitBytes, [](EngineStats& s, double v) { s.allocations.bytes = static_cast<uint64_t>(v); }},
            {"cpu.load", "", [](EngineStats& s, double v) { s.cpuLoad = v; }},
        };
        static_assert(std::size(statTable) == static_cast<size_t>(Stat::Count), "every Stat has a line in the table");

        constexpr const char* frameTimeName = "frame.time";
        constexpr const char* passFields[] = {"drawCalls", "triangles", "entitiesSeen", "entitiesDrawn"};
        constexpr StatRole::Kind passKinds[] = {StatRole::Kind::PassDrawCalls, StatRole::Kind::PassTriangles, StatRole::Kind::PassSeen, StatRole::Kind::PassDrawn};

        // The name a pass or a GPU part keeps in EngineStats: cut to fit. A view, so that finding a series each frame makes no string.
        std::string_view cutName(const char* name)
        {
            return std::string_view(name, std::min(std::strlen(name), seriesNameLength));
        }

    } // namespace

    const StatEntry& statEntry(Stat stat)
    {
        return statTable[static_cast<size_t>(stat)];
    }

    StatTopics::StatTopics(Telemetry& core) : core_(core)
    {
        passes_.reserve(maxSeries);
        gpuParts_.reserve(maxSeries);
        for (size_t i = 0; i < scalars_.size(); ++i) scalars_[i] = make(statTable[i].name, {StatRole::Kind::Scalar, static_cast<uint16_t>(i)}, statTable[i].unit);
        frameTime_ = make(frameTimeName, {StatRole::Kind::FrameTime, 0}, unitMilliseconds);
    }

    // Topics are Armed and pinned from the start; a name the core refuses is not recorded (and said).
    Topic* StatTopics::make(const std::string& name, StatRole role, const char* unit)
    {
        try {
            Topic& topic = core_.topics().add({name, SignalKind::Metric, statsOwner, TelemetryMode::Armed, false, TelemetryMode::Armed, unit});
            if (roles_.size() <= topic.id()) roles_.resize(topic.id() + 1);
            roles_[topic.id()] = role;
            return &topic;
        } catch (const std::invalid_argument& error) {
            LENS_LOG(warn, "Statistics: '{}' is not recorded: {}", name, error.what());
            return nullptr;
        }
    }

    void StatTopics::emit(Stat stat, double value)
    {
        if (Topic* topic = scalars_[static_cast<size_t>(stat)]) LENS_METRIC(*topic, value);
    }

    void StatTopics::frameTime(double milliseconds)
    {
        if (frameTime_ != nullptr) LENS_METRIC(*frameTime_, milliseconds);
    }

    StatTopics::PassSeries* StatTopics::passSeries(const char* name)
    {
        const std::string_view cut = cutName(name);
        for (PassSeries& series : passes_) {
            if (series.name == cut) return &series;
        }
        if (passes_.size() >= maxSeries) return nullptr;
        PassSeries series;
        series.name = std::string(cut);
        const uint16_t index = static_cast<uint16_t>(passes_.size());
        for (size_t i = 0; i < series.topics.size(); ++i) series.topics[i] = make("pass." + series.name + "." + passFields[i], {passKinds[i], index}, ""); // a refused one stays null: it is said once, not every frame
        passes_.push_back(std::move(series));
        return &passes_.back();
    }

    StatTopics::GpuSeries* StatTopics::gpuSeries(const char* name)
    {
        const std::string_view cut = cutName(name);
        for (GpuSeries& series : gpuParts_) {
            if (series.name == cut) return &series;
        }
        if (gpuParts_.size() >= maxSeries) return nullptr;
        GpuSeries series;
        series.name = std::string(cut);
        series.topic = make("gpu." + series.name, {StatRole::Kind::GpuPass, static_cast<uint16_t>(gpuParts_.size())}, unitMilliseconds);
        gpuParts_.push_back(std::move(series));
        return &gpuParts_.back();
    }

    void StatTopics::pass(const char* name, uint32_t drawCalls, uint64_t triangles, uint32_t entitiesSeen, uint32_t entitiesDrawn)
    {
        PassSeries* series = passSeries(name);
        if (series == nullptr) return;
        const double values[] = {static_cast<double>(drawCalls), static_cast<double>(triangles), static_cast<double>(entitiesSeen), static_cast<double>(entitiesDrawn)};
        for (size_t i = 0; i < series->topics.size(); ++i) {
            if (series->topics[i] != nullptr) LENS_METRIC(*series->topics[i], values[i]);
        }
    }

    void StatTopics::gpuPass(const char* name, double milliseconds)
    {
        GpuSeries* series = gpuSeries(name);
        if (series != nullptr && series->topic != nullptr) LENS_METRIC(*series->topic, milliseconds);
    }

} // Lens::Internal

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include <lens/profiling/Stats.hpp>
#include "engine/telemetry/Telemetry.hpp"

namespace Lens::Internal {

    // The single numbers of EngineStats, one metric topic each (decision #156): the order here is the order of kStatTable in StatTopics.cpp, which names each topic and says where its value goes.
    enum class Stat : uint8_t {
        StageEvents, StageEntities, StageAcquire, StageRecord, StagePresent,
        DrawCalls, Triangles,
        Entities, Meshes, Materials,
        GpuUsed, GpuBudget, MeshBytes, TextureBytes, ProcessBytes,
        PhysicsBodies, PhysicsAwake, PhysicsSteps, PhysicsStepMs, PhysicsThreads,
        AllocationsCounted, Allocations, AllocatedBytes,
        CpuLoad,
        Count
    };

    // What a metric topic of the statistics means, so that a signal can be put back where it belongs.
    struct StatRole {
        enum class Kind : uint8_t { None, FrameTime, Scalar, PassDrawCalls, PassTriangles, PassSeen, PassDrawn, GpuPass };
        Kind kind{Kind::None};
        uint16_t index{0}; // the Stat for a scalar; the series (the pass, the GPU part) for the others
    };

    // The metric topics of Engine::stats(): they are made once, the producers emit through them, and StatsCollector reads them back to assemble the struct. Every topic is made already pinned to Armed, so the
    // statistics do not depend on the inspection mode; whether they are collected at all is the producer's choice (the developer setting `collectStats`).
    //
    // The render passes and the parts of the GPU frame come and go by name, so they get their topics the first time a name is seen (at most maxSeries of each, the names cut to what PassStats keeps).
    class StatTopics {
    public:
        static constexpr size_t maxSeries = 32;

        explicit StatTopics(Telemetry& core);

        // Producers: call these between the core's beginFrame and endFrame. While the topic is Off nothing is stored.
        void emit(Stat stat, double value);
        void frameTime(double milliseconds);
        void pass(const char* name, uint32_t drawCalls, uint64_t triangles, uint32_t entitiesSeen, uint32_t entitiesDrawn);
        void gpuPass(const char* name, double milliseconds);

        // What a topic of the core means to the statistics (None for one that is not theirs).
        [[nodiscard]] StatRole roleOf(uint32_t topicId) const { return topicId < roles_.size() ? roles_[topicId] : StatRole{}; }
        [[nodiscard]] const char* passName(size_t series) const { return passes_[series].name.c_str(); }
        [[nodiscard]] const char* gpuPassName(size_t series) const { return gpuParts_[series].name.c_str(); }

    private:
        struct PassSeries {
            std::string name;
            std::array<Topic*, 4> topics{}; // drawCalls, triangles, seen, drawn
        };
        struct GpuSeries {
            std::string name;
            Topic* topic{nullptr};
        };

        Topic* make(const std::string& name, StatRole role, const char* unit);
        [[nodiscard]] PassSeries* passSeries(const char* name);
        [[nodiscard]] GpuSeries* gpuSeries(const char* name);

        Telemetry& core_;
        std::array<Topic*, static_cast<size_t>(Stat::Count)> scalars_{};
        Topic* frameTime_{nullptr};
        std::vector<StatRole> roles_;  // by topic id
        std::vector<PassSeries> passes_;
        std::vector<GpuSeries> gpuParts_;
    };

    // Where the value of a scalar goes in the struct, and the name of its topic. Declared here so the tests can walk the table.
    struct StatEntry {
        const char* name;
        const char* unit; // "ms", "B" or "" for a plain number
        void (*apply)(EngineStats&, double);
    };
    [[nodiscard]] const StatEntry& statEntry(Stat stat);

} // Lens::Internal

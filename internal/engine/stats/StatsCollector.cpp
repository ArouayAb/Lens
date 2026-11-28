#include "engine/stats/StatsCollector.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace Lens::Internal {

    void StatsCollector::addFrameTime(double milliseconds)
    {
        history_[next_] = milliseconds;
        next_ = (next_ + 1) % historySize;
        count_ = std::min(count_ + 1, historySize);

        // While the history is not full yet, the valid entries are the first `count_` ones in storage.
        const auto sortedEnd = sorted_.begin() + static_cast<std::ptrdiff_t>(count_);
        std::copy(history_.begin(), history_.begin() + static_cast<std::ptrdiff_t>(count_), sorted_.begin());
        double total = 0.0;
        for (auto it = sorted_.begin(); it != sortedEnd; ++it) total += *it;
        std::sort(sorted_.begin(), sortedEnd);
        const auto& sorted = sorted_;

        FrameTimeStats& frameTime = stats_.frameTime;
        frameTime.latest = milliseconds;
        frameTime.average = total / static_cast<double>(count_);
        frameTime.minimum = sorted[0];
        frameTime.maximum = sorted[count_ - 1]; // the array is longer than what is valid
        // The slowest 1%: with 120 frames that is the worst one, so use the 99th percentile by rank (rounded up).
        const auto rank = static_cast<size_t>(std::ceil(0.99 * static_cast<double>(count_)));
        frameTime.onePercentLow = sorted[std::min(std::max<size_t>(rank, 1), count_) - 1];
        stats_.fps = frameTime.average > 0.0 ? 1000.0 / frameTime.average : 0.0;
    }

    void StatsCollector::beginPasses()
    {
        stats_.passCount = 0;
        passSlot_.fill(unused);
    }

    void StatsCollector::beginGpuPasses()
    {
        stats_.gpuPassCount = 0;
        gpuSlot_.fill(unused);
    }

    // The name of a pass or a GPU part, cut to what the struct keeps (the topics were made from a name that is already cut).
    template <size_t N>
    static void copyName(char (&to)[N], const char* from)
    {
        const size_t length = std::min(std::strlen(from), N - 1);
        std::copy_n(from, length, to);
        to[length] = '\0';
    }

    void StatsCollector::assemblePass(const StatTopics& topics, const StatRole& role, double value)
    {
        int& slot = passSlot_[role.index];
        if (slot == unused) {
            if (stats_.passCount >= static_cast<uint32_t>(maxPassStats)) return; // the first maxPassStats are kept
            slot = static_cast<int>(stats_.passCount++);
            stats_.passes[slot] = PassStats{};
            copyName(stats_.passes[slot].name, topics.passName(role.index));
        }
        PassStats& pass = stats_.passes[slot];
        switch (role.kind) {
        case StatRole::Kind::PassDrawCalls: pass.drawCalls = static_cast<uint32_t>(value); break;
        case StatRole::Kind::PassTriangles: pass.triangles = static_cast<uint64_t>(value); break;
        case StatRole::Kind::PassSeen: pass.entitiesSeen = static_cast<uint32_t>(value); break;
        case StatRole::Kind::PassDrawn: pass.entitiesDrawn = static_cast<uint32_t>(value); break;
        default: break;
        }
    }

    void StatsCollector::assembleGpuPass(const StatTopics& topics, const StatRole& role, double value)
    {
        int& slot = gpuSlot_[role.index];
        if (slot == unused) {
            if (stats_.gpuPassCount >= static_cast<uint32_t>(maxGpuPasses)) return; // the first maxGpuPasses are kept
            slot = static_cast<int>(stats_.gpuPassCount++);
            copyName(stats_.gpuPasses[slot].name, topics.gpuPassName(role.index));
        }
        stats_.gpuPasses[slot].milliseconds = value;
    }

    void StatsCollector::assemble(const StatTopics& topics, const FrameStore::FrameView& frame, size_t first)
    {
        for (size_t i = first; i < frame.size(); ++i) {
            const Signal& signal = frame[i];
            if (signal.kind != SignalKind::Metric) continue;
            const StatRole role = topics.roleOf(signal.topic);
            switch (role.kind) {
            case StatRole::Kind::None: break;
            case StatRole::Kind::FrameTime: addFrameTime(signal.first); break;
            case StatRole::Kind::Scalar: statEntry(static_cast<Stat>(role.index)).apply(stats_, signal.first); break;
            case StatRole::Kind::GpuPass: assembleGpuPass(topics, role, signal.first); break;
            default: assemblePass(topics, role, signal.first); break;
            }
        }
    }

    double StatsCollector::historyAt(size_t index) const
    {
        if (index >= count_) { return 0.0; }
        // Oldest first: when the buffer is full the oldest is at `next_`; before that it is at 0.
        const size_t oldest = count_ == historySize ? next_ : 0;
        return history_[(oldest + index) % historySize];
    }

} // Lens::Internal

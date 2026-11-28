#include "engine/stats/StatsCollector.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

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

    void StatsCollector::setPasses(const PassStats* passes, size_t count)
    {
        const size_t kept = std::min(count, static_cast<size_t>(maxPassStats));
        stats_.passCount = static_cast<uint32_t>(kept);
        std::copy_n(passes, kept, stats_.passes);
    }

    void StatsCollector::setGpuPasses(const std::vector<Rhi::GpuTiming>& timings)
    {
        const size_t count = std::min(timings.size(), static_cast<size_t>(maxGpuPasses));
        stats_.gpuPassCount = static_cast<uint32_t>(count);
        for (size_t i = 0; i < count; ++i) {
            GpuPassTime& pass = stats_.gpuPasses[i];
            const std::string& name = timings[i].name;
            const size_t length = std::min(name.size(), sizeof(pass.name) - 1);
            std::copy_n(name.begin(), length, pass.name);
            pass.name[length] = '\0';
            pass.milliseconds = timings[i].milliseconds;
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

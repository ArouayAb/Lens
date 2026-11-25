#include "engine/StatsCollector.hpp"
#include "util/Log.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace Lens::Internal {

    void StatsCollector::addFrameTime(double milliseconds)
    {
        LENS_LOG_BEGIN(trace, "StatsCollector::addFrameTime", milliseconds);
        history_[next_] = milliseconds;
        next_ = (next_ + 1) % historySize;
        count_ = std::min(count_ + 1, historySize);

        std::vector<double> sorted(history_.begin(), history_.begin() + static_cast<std::ptrdiff_t>(count_));
        // While the history is not full yet, the valid entries are the first `count_` ones in storage.
        double total = 0.0;
        for (const double value : sorted) total += value;
        std::sort(sorted.begin(), sorted.end());

        FrameTimeStats& frameTime = stats_.frameTime;
        frameTime.latest = milliseconds;
        frameTime.average = total / static_cast<double>(count_);
        frameTime.minimum = sorted.front();
        frameTime.maximum = sorted.back();
        // The slowest 1%: with 120 frames that is the worst one, so use the 99th percentile by rank (rounded up).
        const auto rank = static_cast<size_t>(std::ceil(0.99 * static_cast<double>(count_)));
        frameTime.onePercentLow = sorted[std::min(std::max<size_t>(rank, 1), count_) - 1];
        stats_.fps = frameTime.average > 0.0 ? 1000.0 / frameTime.average : 0.0;
        LENS_LOG_END(trace, "StatsCollector::addFrameTime");
    }

    void StatsCollector::setGpuPasses(const std::vector<Rhi::GpuTiming>& timings)
    {
        LENS_LOG_BEGIN(trace, "StatsCollector::setGpuPasses", timings);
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
        LENS_LOG_END(trace, "StatsCollector::setGpuPasses");
    }

    double StatsCollector::historyAt(size_t index) const
    {
        LENS_LOG_BEGIN(trace, "StatsCollector::historyAt", index);
        if (index >= count_) { LENS_LOG_END(trace, "StatsCollector::historyAt", 0.0); return 0.0; }
        // Oldest first: when the buffer is full the oldest is at `next_`; before that it is at 0.
        const size_t oldest = count_ == historySize ? next_ : 0;
        LENS_RETURN(trace, "StatsCollector::historyAt", history_[(oldest + index) % historySize]);
    }

} // Lens::Internal

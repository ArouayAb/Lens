#include "Statistics.hpp"

#include <algorithm>
#include <functional>

namespace Bench {

    void FrameStatistics::add(const Frame& frame)
    {
        frameMs_.push_back(frame.frameMs);
        totalFrameMs_ += frame.frameMs;
        if (frame.gpuMs > 0.0) {
            gpuTotal_ += frame.gpuMs;
            ++gpuFrames_;
        }
        stepTotal_ += frame.physicsStepMs;
        stepCount_ += frame.physicsSteps;
        drawCallTotal_ += frame.drawCalls;
        triangleTotal_ += frame.triangles;
        peakBodies_ = std::max(peakBodies_, frame.bodies);
        peakMemory_ = std::max(peakMemory_, frame.memoryBytes);
        peakGpu_ = std::max(peakGpu_, frame.gpuBytes);
        peakTextures_ = std::max(peakTextures_, frame.textureBytes);
        peakMeshes_ = std::max(peakMeshes_, frame.meshBytes);
    }

    double FrameStatistics::averageFrameMs() const
    {
        return frameMs_.empty() ? 0.0 : totalFrameMs_ / static_cast<double>(frameMs_.size());
    }

    double FrameStatistics::onePercentLowFps() const
    {
        if (frameMs_.empty()) return 0.0;
        std::vector<double> sorted = frameMs_;
        std::sort(sorted.begin(), sorted.end(), std::greater<>());
        const size_t count = std::max<size_t>(1, sorted.size() / 100);
        double sum = 0.0;
        for (size_t i = 0; i < count; ++i) sum += sorted[i];
        const double average = sum / static_cast<double>(count);
        return average > 0.0 ? 1000.0 / average : 0.0;
    }

    double FrameStatistics::averageGpuMs() const
    {
        return gpuFrames_ == 0 ? 0.0 : gpuTotal_ / static_cast<double>(gpuFrames_);
    }

    double FrameStatistics::averagePhysicsStepMs() const
    {
        return stepCount_ == 0 ? 0.0 : stepTotal_ / static_cast<double>(stepCount_);
    }

    uint64_t FrameStatistics::averageDrawCalls() const
    {
        return frameMs_.empty() ? 0 : drawCallTotal_ / frameMs_.size();
    }

    uint64_t FrameStatistics::averageTriangles() const
    {
        return frameMs_.empty() ? 0 : triangleTotal_ / frameMs_.size();
    }

} // Bench

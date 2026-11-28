#pragma once

#include <cstdint>
#include <vector>

namespace Bench {

    // The numbers of a scene, collected frame by frame: add what each frame cost, ask for the summary at the end.
    class FrameStatistics {
    public:
        struct Frame {
            double frameMs;
            double gpuMs{0.0};         // 0 when the GPU cannot time itself
            double physicsStepMs{0.0}; // the time of all the steps of the frame
            uint32_t physicsSteps{0};
            uint32_t bodies{0};
            uint32_t drawCalls{0};
            uint64_t triangles{0};
            uint64_t memoryBytes{0};     // the program's, as the system counts it
            uint64_t gpuBytes{0};        // the engine's buffers and textures
            uint64_t textureBytes{0};    // of those
            uint64_t meshBytes{0};
        };

        void add(const Frame& frame);

        [[nodiscard]] uint32_t frames() const { return static_cast<uint32_t>(frameMs_.size()); }
        [[nodiscard]] double totalMs() const { return totalFrameMs_; }
        [[nodiscard]] double averageFrameMs() const;
        // The frame rate of the slowest 1% of frames (their average time, as a rate): what a run feels like when it hitches. With fewer than 100 frames, the slowest one.
        [[nodiscard]] double onePercentLowFps() const;
        // Over the frames that had a GPU time.
        [[nodiscard]] double averageGpuMs() const;
        // The cost of one physics step: the total time of the steps over their number (a frame that was too short for a step runs none, so an average over frames would say less).
        [[nodiscard]] double averagePhysicsStepMs() const;
        [[nodiscard]] uint32_t peakBodies() const { return peakBodies_; }
        [[nodiscard]] uint64_t averageDrawCalls() const;
        [[nodiscard]] uint64_t averageTriangles() const;
        [[nodiscard]] uint64_t peakMemoryBytes() const { return peakMemory_; }
        [[nodiscard]] uint64_t peakGpuBytes() const { return peakGpu_; }
        [[nodiscard]] uint64_t peakTextureBytes() const { return peakTextures_; }
        [[nodiscard]] uint64_t peakMeshBytes() const { return peakMeshes_; }

    private:
        std::vector<double> frameMs_;
        double totalFrameMs_{0.0};
        double gpuTotal_{0.0};
        uint32_t gpuFrames_{0};
        double stepTotal_{0.0};
        uint64_t stepCount_{0};
        uint64_t drawCallTotal_{0};
        uint64_t triangleTotal_{0};
        uint32_t peakBodies_{0};
        uint64_t peakMemory_{0};
        uint64_t peakGpu_{0};
        uint64_t peakTextures_{0};
        uint64_t peakMeshes_{0};
    };

} // Bench

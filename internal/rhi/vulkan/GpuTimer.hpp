#pragma once

#include <vulkan/vulkan_core.h>
#include "util/Log.hpp"
#include <lens/core/Immovable.hpp>
#include <string>
#include <vector>
#include "rhi/RenderTarget.hpp"
#include "rhi/vulkan/Device.hpp"

namespace Lens::Rhi::Vulkan {

    // Measures how long regions of a frame take on the GPU, with timestamp queries. A timestamp is a number the GPU writes when it reaches
    // a point in the commands; a region is two of them. There is one query pool per frame in flight: the results of a frame slot are read
    // when that slot comes round again (the caller has waited for its fence by then), so measuring never makes the CPU wait for the GPU.
    class GpuTimer : Immovable {
    public:
        GpuTimer(const Device& device, uint32_t frameSlots);
        ~GpuTimer();

        // False if the graphics queue cannot take timestamps: everything below then does nothing.
        [[nodiscard]] bool enabled() const noexcept { return enabled_; }

        // Starts the frame slot's measuring: reads what the slot's previous frame measured (its fence must have been waited for), then
        // resets the slot's queries. Records into `commandBuffer`, outside of a render pass.
        void beginFrame(VkCommandBuffer commandBuffer, uint32_t slot);

        void begin(VkCommandBuffer commandBuffer, const char* name);
        void end(VkCommandBuffer commandBuffer);

        // What the last frame that was read back measured.
        [[nodiscard]] const std::vector<Rhi::GpuTiming>& results() const noexcept { return results_; }

        static constexpr uint32_t maxQueries = 32; // two for each region: 16 regions in a frame

    private:
        struct Region {
            std::string name;
            uint32_t first;
            uint32_t last{UINT32_MAX};
        };
        struct Slot {
            VkQueryPool pool{VK_NULL_HANDLE};
            std::vector<Region> regions;
            uint32_t used{0};
        };

        void write(VkCommandBuffer commandBuffer, uint32_t query);
        void collect(Slot& slot);

        VkDevice device_;
        float periodNanoseconds_;
        uint64_t validMask_;
        bool enabled_{false};
        std::vector<Slot> slots_;
        uint32_t current_{0};
        std::vector<uint32_t> open_; // indices of the regions that have begun and not ended, innermost last
        std::vector<Rhi::GpuTiming> results_;
    };

} // Lens::Rhi::Vulkan

#pragma once

#include <vulkan/vulkan_core.h>
#include "util/Log.hpp"
#include <vector>
#include "rhi/vulkan/Device.hpp"
#include "rhi/vulkan/VkUtils.hpp"

namespace Lens::Rhi::Vulkan {

    // Semaphores order GPU work against other GPU work; fences let the CPU wait for the GPU.
    //  - imageAvailable[frame]:  signaled when the swapchain hands us an image (per frame in flight)
    //  - renderFinished[image]:  signaled when drawing is done; presentation waits for it (per swapchain image,
    //                            because the presentation engine holds it until that image is acquired again)
    //  - inFlightFence[frame]:   signaled when the GPU finished the frame that used this slot
    //  - imageInFlight[image]:   which frame's fence last used this image (null if none)
    class Synchronization : Immovable {
    public:
        Synchronization(const Device& device, uint32_t swapchainImageCount, uint32_t framesInFlight);
        ~Synchronization();

        [[nodiscard]] VkSemaphore imageAvailable(uint32_t frame) const { return imageAvailable_.at(frame); }
        [[nodiscard]] VkSemaphore renderFinished(uint32_t image) const { return renderFinished_.at(image); }
        [[nodiscard]] VkFence inFlightFence(uint32_t frame) const { return inFlightFences_.at(frame); }
        [[nodiscard]] VkFence& imageInFlight(uint32_t image) { return imagesInFlight_.at(image); }

    private:
        void destroy() noexcept;

        VkDevice device_;
        std::vector<VkSemaphore> imageAvailable_;
        std::vector<VkSemaphore> renderFinished_;
        std::vector<VkFence> inFlightFences_;
        std::vector<VkFence> imagesInFlight_;
    };

} // Lens::Rhi::Vulkan

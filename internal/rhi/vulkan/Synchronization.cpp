#include "rhi/vulkan/Synchronization.hpp"
#include "util/Log.hpp"

namespace Lens::Rhi::Vulkan {

    Synchronization::Synchronization(const Device& device, uint32_t swapchainImageCount, uint32_t framesInFlight) :
        device_(device.handle()),
        imageAvailable_(framesInFlight, VK_NULL_HANDLE),
        renderFinished_(swapchainImageCount, VK_NULL_HANDLE),
        inFlightFences_(framesInFlight, VK_NULL_HANDLE),
        imagesInFlight_(swapchainImageCount, VK_NULL_HANDLE)
    {
        LENS_LOG_BEGIN(trace, "Synchronization::Synchronization", device, swapchainImageCount, framesInFlight);
        VkSemaphoreCreateInfo semaphoreInfo{};
        semaphoreInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;

        VkFenceCreateInfo fenceInfo{};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT; // so the very first wait does not block forever

        try {
            for (auto& semaphore : imageAvailable_) {
                LENS_VK_CHECK(vkCreateSemaphore(device_, &semaphoreInfo, nullptr, &semaphore));
            }
            for (auto& semaphore : renderFinished_) {
                LENS_VK_CHECK(vkCreateSemaphore(device_, &semaphoreInfo, nullptr, &semaphore));
            }
            for (auto& fence : inFlightFences_) {
                LENS_VK_CHECK(vkCreateFence(device_, &fenceInfo, nullptr, &fence));
            }
        } catch (...) {
            destroy(); // a constructor that throws never runs its destructor, so clean up here
            throw;
        }
        LENS_LOG_END(trace, "Synchronization::Synchronization");
    }

    Synchronization::~Synchronization()
    {
        LENS_LOG_BEGIN(trace, "Synchronization::~Synchronization");
        destroy();
        LENS_LOG_END(trace, "Synchronization::~Synchronization");
    }

    void Synchronization::destroy() noexcept
    {
        LENS_LOG_BEGIN(trace, "Synchronization::destroy");
        // Destroying VK_NULL_HANDLE is allowed, so this is safe after a partial construction.
        for (auto semaphore : imageAvailable_) vkDestroySemaphore(device_, semaphore, nullptr);
        for (auto semaphore : renderFinished_) vkDestroySemaphore(device_, semaphore, nullptr);
        for (auto fence : inFlightFences_) vkDestroyFence(device_, fence, nullptr);
        LENS_LOG_END(trace, "Synchronization::destroy");
    }

} // Lens::Rhi::Vulkan

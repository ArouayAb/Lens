#include "rhi/vulkan/commands/Synchronization.hpp"

#include "util/diagnostics/ScopeGuard.hpp"

namespace Lens::Rhi::Vulkan {

    Synchronization::Synchronization(const Device& device, uint32_t swapchainImageCount, uint32_t framesInFlight) :
        device_(device.handle()),
        imageAvailable_(framesInFlight, VK_NULL_HANDLE),
        renderFinished_(swapchainImageCount, VK_NULL_HANDLE),
        inFlightFences_(framesInFlight, VK_NULL_HANDLE),
        imagesInFlight_(swapchainImageCount, VK_NULL_HANDLE)
    {
        VkSemaphoreCreateInfo semaphoreInfo{};
        semaphoreInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;

        VkFenceCreateInfo fenceInfo{};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT; // so the very first wait does not block forever

        { // a constructor that throws never runs its destructor, so clean up here
            const auto rollback = Internal::onFailure([&] { destroy(); });
            for (auto& semaphore : imageAvailable_) {
                LENS_VK_CHECK(vkCreateSemaphore(device_, &semaphoreInfo, nullptr, &semaphore));
            }
            for (auto& semaphore : renderFinished_) {
                LENS_VK_CHECK(vkCreateSemaphore(device_, &semaphoreInfo, nullptr, &semaphore));
            }
            for (auto& fence : inFlightFences_) {
                LENS_VK_CHECK(vkCreateFence(device_, &fenceInfo, nullptr, &fence));
            }
        }
    }

    Synchronization::~Synchronization()
    {
        destroy();
    }

    void Synchronization::destroy() noexcept
    {
        // Destroying VK_NULL_HANDLE is allowed, so this is safe after a partial construction.
        for (auto semaphore : imageAvailable_) vkDestroySemaphore(device_, semaphore, nullptr);
        for (auto semaphore : renderFinished_) vkDestroySemaphore(device_, semaphore, nullptr);
        for (auto fence : inFlightFences_) vkDestroyFence(device_, fence, nullptr);
    }

} // Lens::Rhi::Vulkan

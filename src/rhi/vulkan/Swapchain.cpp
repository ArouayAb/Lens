#include <lens/rhi/vulkan/Swapchain.hpp>

#include <algorithm>
#include <limits>
#include <lens/rhi/vulkan/SwapchainSupportDetails.hpp>

namespace Lens::Rhi::Vulkan {

    namespace {

        VkSurfaceFormatKHR chooseSurfaceFormat(const std::vector<VkSurfaceFormatKHR>& available)
        {
            for (const auto& format : available) {
                if (format.format == VK_FORMAT_B8G8R8A8_SRGB && format.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
                    return format;
                }
            }
            return available.front();
        }

        VkPresentModeKHR choosePresentMode(const std::vector<VkPresentModeKHR>& available)
        {
            // Vsync on: MAILBOX (low-latency vsync) if available, otherwise FIFO (classic vsync, always available).
            for (const auto& mode : available) {
                if (mode == VK_PRESENT_MODE_MAILBOX_KHR) {
                    return mode;
                }
            }
            return VK_PRESENT_MODE_FIFO_KHR;
        }

        VkExtent2D chooseExtent(const VkSurfaceCapabilitiesKHR& capabilities, const Platform::Window& window)
        {
            if (capabilities.currentExtent.width != std::numeric_limits<uint32_t>::max()) {
                return capabilities.currentExtent; // the platform already told us the size
            }
            const auto [width, height] = window.framebufferSize();
            return {
                std::clamp(static_cast<uint32_t>(width), capabilities.minImageExtent.width, capabilities.maxImageExtent.width),
                std::clamp(static_cast<uint32_t>(height), capabilities.minImageExtent.height, capabilities.maxImageExtent.height)
            };
        }

    } // namespace

    Swapchain::Swapchain(const Platform::Window& window, const Surface& surface, const Device& device, VkSwapchainKHR oldSwapchain) :
        device_(device.handle())
    {
        const auto support = SwapchainSupportDetails::query(device.physical(), surface.handle());
        const VkSurfaceFormatKHR surfaceFormat = chooseSurfaceFormat(support.formats);

        format_ = surfaceFormat.format;
        extent_ = chooseExtent(support.capabilities, window);

        // One more than the minimum, so we never wait on the driver to hand us an image.
        uint32_t imageCount = support.capabilities.minImageCount + 1;
        if (support.capabilities.maxImageCount > 0) {
            imageCount = std::min(imageCount, support.capabilities.maxImageCount);
        }

        VkSwapchainCreateInfoKHR createInfo{};
        createInfo.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
        createInfo.surface = surface.handle();
        createInfo.minImageCount = imageCount;
        createInfo.imageFormat = surfaceFormat.format;
        createInfo.imageColorSpace = surfaceFormat.colorSpace;
        createInfo.imageExtent = extent_;
        createInfo.imageArrayLayers = 1;
        createInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;

        const QueueFamilyIndices& families = device.queueFamilies();
        const uint32_t familyIndices[] = {families.graphics, families.present};
        if (families.graphics != families.present) {
            createInfo.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
            createInfo.queueFamilyIndexCount = 2;
            createInfo.pQueueFamilyIndices = familyIndices;
        } else {
            createInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        }

        createInfo.preTransform = support.capabilities.currentTransform;
        createInfo.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        createInfo.presentMode = choosePresentMode(support.presentModes);
        createInfo.clipped = VK_TRUE;
        createInfo.oldSwapchain = oldSwapchain;

        LENS_VK_CHECK(vkCreateSwapchainKHR(device_, &createInfo, nullptr, &swapchain_));

        uint32_t actualCount = 0;
        LENS_VK_CHECK(vkGetSwapchainImagesKHR(device_, swapchain_, &actualCount, nullptr));
        images_.resize(actualCount);
        LENS_VK_CHECK(vkGetSwapchainImagesKHR(device_, swapchain_, &actualCount, images_.data()));
    }

    Swapchain::~Swapchain()
    {
        vkDestroySwapchainKHR(device_, swapchain_, nullptr);
    }

} // Lens::Rhi::Vulkan

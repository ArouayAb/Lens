#include "rhi/vulkan/Swapchain.hpp"
#include "util/Log.hpp"

#include <algorithm>
#include <limits>
#include "rhi/vulkan/SwapchainSupportDetails.hpp"

namespace Lens::Rhi::Vulkan {

    namespace {

        VkSurfaceFormatKHR chooseSurfaceFormat(const std::vector<VkSurfaceFormatKHR>& available)
        {
            LENS_LOG_BEGIN(debug, "chooseSurfaceFormat", available);
            for (const auto& format : available) {
                if (format.format == VK_FORMAT_B8G8R8A8_SRGB && format.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
                    { LENS_LOG_END(debug, "chooseSurfaceFormat", format); return format; }
                }
            }
            LENS_RETURN(debug, "chooseSurfaceFormat", available.front());
        }

        bool has(const std::vector<VkPresentModeKHR>& available, VkPresentModeKHR mode)
        {
            LENS_LOG_BEGIN(debug, "has", available, mode);
            LENS_RETURN(debug, "has", std::find(available.begin(), available.end(), mode) != available.end());
        }

        // Off: show frames immediately (may tear). On: FIFO, classic vsync, always available. LowLatency: MAILBOX, which
        // syncs to the display but replaces waiting frames with the newest one. What is missing becomes On.
        VkPresentModeKHR choosePresentMode(const std::vector<VkPresentModeKHR>& available, Rhi::VsyncMode vsync)
        {
            LENS_LOG_BEGIN(debug, "choosePresentMode", available, vsync);
            if (vsync == Rhi::VsyncMode::Off && has(available, VK_PRESENT_MODE_IMMEDIATE_KHR)) {
                { LENS_LOG_END(debug, "choosePresentMode", VK_PRESENT_MODE_IMMEDIATE_KHR); return VK_PRESENT_MODE_IMMEDIATE_KHR; }
            }
            if (vsync == Rhi::VsyncMode::LowLatency && has(available, VK_PRESENT_MODE_MAILBOX_KHR)) {
                { LENS_LOG_END(debug, "choosePresentMode", VK_PRESENT_MODE_MAILBOX_KHR); return VK_PRESENT_MODE_MAILBOX_KHR; }
            }
            { LENS_LOG_END(debug, "choosePresentMode", VK_PRESENT_MODE_FIFO_KHR); return VK_PRESENT_MODE_FIFO_KHR; }
        }

        VkExtent2D chooseExtent(const VkSurfaceCapabilitiesKHR& capabilities, Rhi::Extent windowSize)
        {
            LENS_LOG_BEGIN(debug, "chooseExtent", capabilities, windowSize);
            if (capabilities.currentExtent.width != std::numeric_limits<uint32_t>::max()) {
                LENS_RETURN(debug, "chooseExtent", capabilities.currentExtent); // the platform already told us the size
            }
            LENS_RETURN(debug, "chooseExtent", VkExtent2D{
                std::clamp(windowSize.width, capabilities.minImageExtent.width, capabilities.maxImageExtent.width),
                std::clamp(windowSize.height, capabilities.minImageExtent.height, capabilities.maxImageExtent.height)
            });
        }

    } // namespace

    uint32_t Swapchain::supportedVsyncModes(const std::vector<VkPresentModeKHR>& presentModes)
    {
        LENS_LOG_BEGIN(debug, "Swapchain::supportedVsyncModes", presentModes);
        uint32_t modes = Rhi::vsyncBit(Rhi::VsyncMode::On);
        if (has(presentModes, VK_PRESENT_MODE_IMMEDIATE_KHR)) modes |= Rhi::vsyncBit(Rhi::VsyncMode::Off);
        if (has(presentModes, VK_PRESENT_MODE_MAILBOX_KHR)) modes |= Rhi::vsyncBit(Rhi::VsyncMode::LowLatency);
        { LENS_LOG_END(debug, "Swapchain::supportedVsyncModes", modes); return modes; }
    }

    Swapchain::Swapchain(const Surface& surface, const Device& device, Rhi::Extent windowSize, Rhi::VsyncMode vsync,
                         VkSwapchainKHR oldSwapchain) :
        device_(device.handle())
    {
        LENS_LOG_BEGIN(info, "Swapchain::Swapchain", surface, device, windowSize, vsync, oldSwapchain);
        const auto support = SwapchainSupportDetails::query(device.physical(), surface.handle());
        const VkSurfaceFormatKHR surfaceFormat = chooseSurfaceFormat(support.formats);

        format_ = surfaceFormat.format;
        extent_ = chooseExtent(support.capabilities, windowSize);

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
        createInfo.presentMode = choosePresentMode(support.presentModes, vsync);
        createInfo.clipped = VK_TRUE;
        createInfo.oldSwapchain = oldSwapchain;

        LENS_VK_CHECK(vkCreateSwapchainKHR(device_, &createInfo, nullptr, &swapchain_));

        uint32_t actualCount = 0;
        LENS_VK_CHECK(vkGetSwapchainImagesKHR(device_, swapchain_, &actualCount, nullptr));
        images_.resize(actualCount);
        LENS_VK_CHECK(vkGetSwapchainImagesKHR(device_, swapchain_, &actualCount, images_.data()));
        LENS_LOG_END(info, "Swapchain::Swapchain");
    }

    Swapchain::~Swapchain()
    {
        LENS_LOG_BEGIN(info, "Swapchain::~Swapchain");
        vkDestroySwapchainKHR(device_, swapchain_, nullptr);
        LENS_LOG_END(info, "Swapchain::~Swapchain");
    }

} // Lens::Rhi::Vulkan

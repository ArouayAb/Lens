// Tests of Debug: the routing of the validation layer's messages.
#include <doctest/doctest.h>

#include <algorithm>
#include <cstring>
#include "rhi/vulkan/core/Debug.hpp"
#include "rhi/vulkan/core/Instance.hpp"

using namespace Lens::Rhi::Vulkan;

TEST_CASE("the validation layer asked for is the Khronos one")
{
    const auto& layers = Debug::validationLayers();
    REQUIRE_FALSE(layers.empty());
    CHECK(std::any_of(layers.begin(), layers.end(), [](const char* name) { return std::strcmp(name, "VK_LAYER_KHRONOS_validation") == 0; }));
}

TEST_CASE("the messenger asks for warnings and errors, in all kinds of messages, and has a callback")
{
    VkDebugUtilsMessengerCreateInfoEXT info{};
    Debug::fillMessengerCreateInfo(info);
    CHECK(info.sType == VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT);
    CHECK((info.messageSeverity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) != 0);
    CHECK((info.messageSeverity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT) != 0);
    CHECK((info.messageType & VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT) != 0);
    CHECK(info.pfnUserCallback != nullptr);
}

TEST_CASE("the layer's callback never asks Vulkan to abort the call")
{
    VkDebugUtilsMessengerCreateInfoEXT info{};
    Debug::fillMessengerCreateInfo(info);
    VkDebugUtilsMessengerCallbackDataEXT data{};
    data.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CALLBACK_DATA_EXT;
    data.pMessage = "a message made up by a test";
    const VkBool32 abort = info.pfnUserCallback(VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT, VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT, &data, nullptr);
    CHECK(abort == VK_FALSE);
}

TEST_CASE("a messenger can be attached to an instance and removed again")
{
    try {
        const Instance instance(false);
        if (!Debug::checkValidationLayerSupport()) {
            MESSAGE("The validation layer is not installed: the messenger is not made, which is allowed");
        }
        CHECK_NOTHROW([&] { const Debug debug(instance); }());
    } catch (const std::exception& error) {
        MESSAGE("No Vulkan here, test skipped: ", error.what());
    }
}

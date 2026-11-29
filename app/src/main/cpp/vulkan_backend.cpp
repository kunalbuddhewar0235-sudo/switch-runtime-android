#include "vulkan_backend.hpp"

#include <vulkan/vulkan.h>
#include <sstream>
#include <string>
#include <vector>

namespace switchruntime {
namespace {
const char* result_name(VkResult result) {
    switch (result) {
        case VK_SUCCESS: return "VK_SUCCESS";
        case VK_ERROR_INCOMPATIBLE_DRIVER: return "VK_ERROR_INCOMPATIBLE_DRIVER";
        case VK_ERROR_INITIALIZATION_FAILED: return "VK_ERROR_INITIALIZATION_FAILED";
        case VK_ERROR_OUT_OF_HOST_MEMORY: return "VK_ERROR_OUT_OF_HOST_MEMORY";
        case VK_ERROR_OUT_OF_DEVICE_MEMORY: return "VK_ERROR_OUT_OF_DEVICE_MEMORY";
        default: return "VkResult";
    }
}
}

std::string query_vulkan_capabilities() {
    VkApplicationInfo app{};
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName = "Switch Translation Runtime";
    app.applicationVersion = VK_MAKE_VERSION(0, 1, 0);
    app.pEngineName = "Native-first translation backend";
    app.engineVersion = VK_MAKE_VERSION(0, 1, 0);
    app.apiVersion = VK_API_VERSION_1_0;

    VkInstanceCreateInfo create{};
    create.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    create.pApplicationInfo = &app;
    VkInstance instance = VK_NULL_HANDLE;
    const VkResult create_result = vkCreateInstance(&create, nullptr, &instance);
    if (create_result != VK_SUCCESS) {
        return std::string("Vulkan instance creation failed: ") + result_name(create_result) + " (" + std::to_string(static_cast<int>(create_result)) + ")";
    }

    std::uint32_t count = 0;
    VkResult result = vkEnumeratePhysicalDevices(instance, &count, nullptr);
    if (result != VK_SUCCESS || count == 0) {
        vkDestroyInstance(instance, nullptr);
        return result == VK_SUCCESS ? "Vulkan loader found no physical device"
                                    : std::string("Vulkan device enumeration failed: ") + result_name(result) + " (" + std::to_string(static_cast<int>(result)) + ")";
    }

    std::vector<VkPhysicalDevice> devices(count);
    result = vkEnumeratePhysicalDevices(instance, &count, devices.data());
    if (result != VK_SUCCESS) {
        vkDestroyInstance(instance, nullptr);
        return std::string("Vulkan device enumeration failed: ") + result_name(result);
    }

    std::ostringstream out;
    out << "Vulkan loader: available; physical devices: " << count;
    for (std::uint32_t i = 0; i < count; ++i) {
        VkPhysicalDeviceProperties properties{};
        vkGetPhysicalDeviceProperties(devices[i], &properties);
        std::uint32_t queue_count = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(devices[i], &queue_count, nullptr);
        std::vector<VkQueueFamilyProperties> queues(queue_count);
        vkGetPhysicalDeviceQueueFamilyProperties(devices[i], &queue_count, queues.data());

        bool graphics_queue = false;
        bool compute_queue = false;
        for (const auto& queue : queues) {
            if (queue.queueCount == 0) continue;
            graphics_queue = graphics_queue || (queue.queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0;
            compute_queue = compute_queue || (queue.queueFlags & VK_QUEUE_COMPUTE_BIT) != 0;
        }
        out << "\nDevice " << i << ": " << properties.deviceName
            << "\n  API: " << VK_VERSION_MAJOR(properties.apiVersion) << "."
            << VK_VERSION_MINOR(properties.apiVersion) << "."
            << VK_VERSION_PATCH(properties.apiVersion)
            << "\n  Type: " << static_cast<int>(properties.deviceType)
            << "\n  Graphics queue: " << (graphics_queue ? "yes" : "no")
            << "\n  Compute queue: " << (compute_queue ? "yes" : "no")
            << "\n  Max 2D image: " << properties.limits.maxImageDimension2D;
    }
    vkDestroyInstance(instance, nullptr);
    return out.str();
}
} // namespace switchruntime

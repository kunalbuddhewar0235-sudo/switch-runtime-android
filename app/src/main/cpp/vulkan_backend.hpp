#pragma once
#include <string>

namespace switchruntime {
// Enumerates the Android Vulkan loader and physical devices without creating
// a guest GPU or emulating NVIDIA hardware.
std::string query_vulkan_capabilities();
}

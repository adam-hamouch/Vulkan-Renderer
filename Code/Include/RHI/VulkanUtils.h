#pragma once

#include <iostream>
#include <stdexcept>
#include <functional>
#include <cstdlib>
#include <set>
#include <optional>
#include <cstdint>
#include <limits>
#include <algorithm>
#include <fstream>
#include <array>
#include <chrono>
#include <vector>

// Inclus explicitement : GLFW a pu etre inclus avant sans GLFW_INCLUDE_VULKAN (ex: Window.h)
#include <vulkan/vulkan.h>

#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>

constexpr uint32_t MAX_FRAMES_IN_FLIGHT = 2;

const uint32_t WIDTH = 2300;
const uint32_t HEIGHT = 1550;

const std::vector<const char*> validationLayers = {
    "VK_LAYER_KHRONOS_validation"
};

#ifdef VULKAN_VALIDATION_LAYERS
constexpr bool enableValidationLayers = true;
#else
constexpr bool enableValidationLayers = false;
#endif

struct SwapChainSupportDetails {
    VkSurfaceCapabilitiesKHR capabilities;
    std::vector<VkSurfaceFormatKHR> formats;
    std::vector<VkPresentModeKHR> presentModes;
};
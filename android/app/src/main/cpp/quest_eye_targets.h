#pragma once
#include <vulkan/vulkan.h>

#include <openxr/openxr_platform.h>

#include <array>
#include <cstdint>
#include <vector>

namespace hpvr::quest {
// The stereo swapchain with its depth images, views and framebuffers: everything that has the size of the eye images.
// One value, so that a new size is made beside the old one and takes its place only when it is complete.
struct EyeTargets {
    XrSwapchain swapchain = XR_NULL_HANDLE;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<XrSwapchainImageVulkanKHR> swapchain_images;
    std::vector<std::array<VkImageView, 2>> image_views;
    std::vector<std::array<VkFramebuffer, 2>> framebuffers;
    std::vector<VkImage> depth_images;
    std::vector<VkDeviceMemory> depth_memories;
    std::vector<std::array<VkImageView, 2>> depth_views;
};
}  // namespace hpvr::quest

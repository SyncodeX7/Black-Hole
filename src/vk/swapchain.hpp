#pragma once

#include <vulkan/vulkan.h>

#include <cstdint>
#include <string>
#include <vector>

namespace eh::vk {

class Swapchain {
public:
    Swapchain() = default;
    ~Swapchain();
    Swapchain(const Swapchain&) = delete;
    Swapchain& operator=(const Swapchain&) = delete;

    void init(VkPhysicalDevice physical, VkDevice device, VkSurfaceKHR surface,
              uint32_t queueFamily, uint32_t width, uint32_t height);
    void recreate(uint32_t width, uint32_t height);
    void shutdown();

    VkSwapchainKHR handle() const { return swapchain_; }
    VkFormat format() const { return format_; }
    VkExtent2D extent() const { return extent_; }
    const std::vector<VkImage>& images() const { return images_; }
    const std::vector<VkImageView>& views() const { return views_; }
    uint32_t imageCount() const { return static_cast<uint32_t>(images_.size()); }

private:
    void create(uint32_t width, uint32_t height, VkFormat preferredFormat);
    void destroyImages();

    VkPhysicalDevice physical_ = VK_NULL_HANDLE;
    VkDevice device_ = VK_NULL_HANDLE;
    VkSurfaceKHR surface_ = VK_NULL_HANDLE;
    uint32_t queueFamily_ = 0;
    VkSwapchainKHR swapchain_ = VK_NULL_HANDLE;
    VkFormat format_ = VK_FORMAT_UNDEFINED;
    VkExtent2D extent_{0, 0};
    std::vector<VkImage> images_;
    std::vector<VkImageView> views_;
};

}  // namespace eh::vk

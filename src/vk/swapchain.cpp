#include "vk/swapchain.hpp"

#include <algorithm>
#include <limits>

#include "core/log.hpp"
#include "vk/vk_common.hpp"

namespace eh::vk {
namespace {

VkSurfaceFormatKHR chooseSurfaceFormat(const std::vector<VkSurfaceFormatKHR>& formats,
                                       VkFormat preferred) {
    if (formats.size() == 1 && formats[0].format == VK_FORMAT_UNDEFINED) {
        return {preferred, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR};
    }
    for (const auto& format : formats) {
        if (format.format == preferred &&
            format.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
            return format;
        }
    }
    for (const auto& format : formats) {
        if (format.format == VK_FORMAT_B8G8R8A8_UNORM ||
            format.format == VK_FORMAT_R8G8B8A8_UNORM) {
            return format;
        }
    }
    return formats[0];
}

VkPresentModeKHR choosePresentMode(const std::vector<VkPresentModeKHR>& modes) {
    for (VkPresentModeKHR mode : modes) {
        if (mode == VK_PRESENT_MODE_MAILBOX_KHR) {
            return mode;
        }
    }
    return VK_PRESENT_MODE_FIFO_KHR;
}

}  // namespace

Swapchain::~Swapchain() { shutdown(); }

void Swapchain::init(VkPhysicalDevice physical, VkDevice device, VkSurfaceKHR surface,
                     uint32_t queueFamily, uint32_t width, uint32_t height) {
    physical_ = physical;
    device_ = device;
    surface_ = surface;
    queueFamily_ = queueFamily;
    create(width, height, VK_FORMAT_B8G8R8A8_UNORM);
}

void Swapchain::recreate(uint32_t width, uint32_t height) {
    // Preserve the chosen format when possible so pipelines stay compatible.
    const VkFormat previous = format_;
    destroyImages();
    create(width, height, previous);
}

void Swapchain::create(uint32_t width, uint32_t height, VkFormat preferredFormat) {
    VkSurfaceCapabilitiesKHR capabilities{};
    EH_VK_CHECK(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical_, surface_, &capabilities));

    uint32_t formatCount = 0;
    EH_VK_CHECK(vkGetPhysicalDeviceSurfaceFormatsKHR(physical_, surface_, &formatCount, nullptr));
    std::vector<VkSurfaceFormatKHR> formats(formatCount);
    EH_VK_CHECK(
        vkGetPhysicalDeviceSurfaceFormatsKHR(physical_, surface_, &formatCount, formats.data()));

    uint32_t presentModeCount = 0;
    EH_VK_CHECK(vkGetPhysicalDeviceSurfacePresentModesKHR(physical_, surface_, &presentModeCount,
                                                          nullptr));
    std::vector<VkPresentModeKHR> presentModes(presentModeCount);
    EH_VK_CHECK(vkGetPhysicalDeviceSurfacePresentModesKHR(physical_, surface_, &presentModeCount,
                                                          presentModes.data()));

    const VkSurfaceFormatKHR surfaceFormat = chooseSurfaceFormat(formats, preferredFormat);
    const VkPresentModeKHR presentMode = choosePresentMode(presentModes);

    VkExtent2D extent;
    if (capabilities.currentExtent.width != std::numeric_limits<uint32_t>::max()) {
        extent = capabilities.currentExtent;
    } else {
        extent.width = std::clamp(width, capabilities.minImageExtent.width,
                                  capabilities.maxImageExtent.width);
        extent.height = std::clamp(height, capabilities.minImageExtent.height,
                                   capabilities.maxImageExtent.height);
    }

    uint32_t imageCount = capabilities.minImageCount + 1;
    if (capabilities.maxImageCount > 0 && imageCount > capabilities.maxImageCount) {
        imageCount = capabilities.maxImageCount;
    }

    VkSwapchainCreateInfoKHR createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    createInfo.surface = surface_;
    createInfo.minImageCount = imageCount;
    createInfo.imageFormat = surfaceFormat.format;
    createInfo.imageColorSpace = surfaceFormat.colorSpace;
    createInfo.imageExtent = extent;
    createInfo.imageArrayLayers = 1;
    createInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    createInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    createInfo.preTransform = capabilities.currentTransform;
    createInfo.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    createInfo.presentMode = presentMode;
    createInfo.clipped = VK_TRUE;
    createInfo.oldSwapchain = VK_NULL_HANDLE;

    EH_VK_CHECK(vkCreateSwapchainKHR(device_, &createInfo, nullptr, &swapchain_));

    uint32_t count = 0;
    EH_VK_CHECK(vkGetSwapchainImagesKHR(device_, swapchain_, &count, nullptr));
    images_.resize(count);
    EH_VK_CHECK(vkGetSwapchainImagesKHR(device_, swapchain_, &count, images_.data()));

    format_ = surfaceFormat.format;
    extent_ = extent;

    views_.resize(images_.size());
    for (size_t i = 0; i < images_.size(); ++i) {
        VkImageViewCreateInfo viewInfo{};
        viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        viewInfo.image = images_[i];
        viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
        viewInfo.format = format_;
        viewInfo.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        EH_VK_CHECK(vkCreateImageView(device_, &viewInfo, nullptr, &views_[i]));
    }

    EH_INFO("swapchain: %ux%u, %u images, format %d, present mode %s", extent_.width,
            extent_.height, count, static_cast<int>(format_),
            presentMode == VK_PRESENT_MODE_MAILBOX_KHR ? "mailbox" : "fifo");
}

void Swapchain::destroyImages() {
    for (VkImageView view : views_) {
        if (view != VK_NULL_HANDLE) {
            vkDestroyImageView(device_, view, nullptr);
        }
    }
    views_.clear();
    images_.clear();
    if (swapchain_ != VK_NULL_HANDLE) {
        vkDestroySwapchainKHR(device_, swapchain_, nullptr);
        swapchain_ = VK_NULL_HANDLE;
    }
}

void Swapchain::shutdown() {
    if (device_ != VK_NULL_HANDLE) {
        destroyImages();
    }
    physical_ = VK_NULL_HANDLE;
    device_ = VK_NULL_HANDLE;
    surface_ = VK_NULL_HANDLE;
}

}  // namespace eh::vk

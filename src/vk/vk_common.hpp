#pragma once

#include <vulkan/vulkan.h>

#include <cstddef>
#include <cstdint>
#include <string>

namespace eh::vk {

struct AllocatedImage {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkExtent2D extent{0, 0};
    VkFormat format = VK_FORMAT_UNDEFINED;
};

struct AllocatedBuffer {
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkDeviceSize size = 0;
    void* mapped = nullptr;
};

const char* resultString(VkResult result);

[[noreturn]] void throwVkError(VkResult result, const char* expression, const char* file, int line);
[[noreturn]] void throwError(const std::string& message);

uint32_t findMemoryType(VkPhysicalDevice physical, uint32_t typeBits,
                        VkMemoryPropertyFlags properties);

AllocatedImage createImage(VkPhysicalDevice physical, VkDevice device, VkExtent2D extent,
                           VkFormat format, VkImageUsageFlags usage, VkImageAspectFlags aspect);

void destroyImage(VkDevice device, AllocatedImage& image);

AllocatedBuffer createBuffer(VkPhysicalDevice physical, VkDevice device, VkDeviceSize size,
                             VkBufferUsageFlags usage, VkMemoryPropertyFlags properties);

void destroyBuffer(VkDevice device, AllocatedBuffer& buffer);

std::string apiVersionString(uint32_t version);

}  // namespace eh::vk

#define EH_VK_CHECK(expression)                                                       \
    do {                                                                              \
        const VkResult eh_vk_result = (expression);                                   \
        if (eh_vk_result != VK_SUCCESS) {                                             \
            ::eh::vk::throwVkError(eh_vk_result, #expression, __FILE__, __LINE__);     \
        }                                                                             \
    } while (0)

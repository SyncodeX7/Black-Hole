#pragma once

#include <vulkan/vulkan.h>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace eh::vk {

struct DeviceInfo {
    uint32_t index = 0;
    std::string name;
    VkPhysicalDeviceType type = VK_PHYSICAL_DEVICE_TYPE_OTHER;
    uint32_t vendorId = 0;
    uint32_t deviceId = 0;
    uint32_t apiVersion = 0;
    uint32_t driverVersion = 0;
    bool usable = false;
};

/// Enumerate Vulkan physical devices without creating a logical device.
std::vector<DeviceInfo> enumerateDevices(std::string& error);
const char* deviceTypeName(VkPhysicalDeviceType type);

class Context {
public:
    Context() = default;
    ~Context();
    Context(const Context&) = delete;
    Context& operator=(const Context&) = delete;

    void createInstance(const std::vector<const char*>& extensions, bool enableValidation);
    void createDevice(VkSurfaceKHR surface, int requestedDeviceIndex);
    void shutdown();

    VkInstance instance() const { return instance_; }
    VkPhysicalDevice physicalDevice() const { return physicalDevice_; }
    VkDevice device() const { return device_; }
    VkQueue queue() const { return queue_; }
    uint32_t queueFamily() const { return queueFamily_; }
    VkCommandPool commandPool() const { return commandPool_; }
    const VkPhysicalDeviceProperties& properties() const { return properties_; }

    void waitIdle() const;
    /// Allocate a one-shot command buffer, run `record`, submit, and wait for the
    /// queue to go idle. Used for setup and readback paths only.
    void submitOneShot(const std::function<void(VkCommandBuffer)>& record);

private:
    VkInstance instance_ = VK_NULL_HANDLE;
    VkDebugUtilsMessengerEXT debugMessenger_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkDevice device_ = VK_NULL_HANDLE;
    VkQueue queue_ = VK_NULL_HANDLE;
    uint32_t queueFamily_ = 0;
    VkCommandPool commandPool_ = VK_NULL_HANDLE;
    VkPhysicalDeviceProperties properties_{};
    bool debugUtilsEnabled_ = false;
};

}  // namespace eh::vk

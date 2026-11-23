#include "vk/context.hpp"

#include <algorithm>
#include <cstring>
#include <limits>

#include "core/log.hpp"
#include "vk/vk_common.hpp"

namespace eh::vk {
namespace {

VKAPI_ATTR VkBool32 VKAPI_CALL debugCallback(
    VkDebugUtilsMessageSeverityFlagBitsEXT severity,
    VkDebugUtilsMessageTypeFlagsEXT /*types*/,
    const VkDebugUtilsMessengerCallbackDataEXT* data, void* /*userData*/) {
    const char* message = data->pMessage ? data->pMessage : "(no message)";
    if ((severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) != 0) {
        EH_ERROR("vulkan: %s", message);
    } else if ((severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT) != 0) {
        EH_WARN("vulkan: %s", message);
    } else {
        EH_DEBUG("vulkan: %s", message);
    }
    return VK_FALSE;
}

bool hasInstanceLayer(const char* name) {
    uint32_t count = 0;
    if (vkEnumerateInstanceLayerProperties(&count, nullptr) != VK_SUCCESS) {
        return false;
    }
    std::vector<VkLayerProperties> layers(count);
    if (vkEnumerateInstanceLayerProperties(&count, layers.data()) != VK_SUCCESS) {
        return false;
    }
    return std::any_of(layers.begin(), layers.end(), [&](const VkLayerProperties& layer) {
        return std::strcmp(layer.layerName, name) == 0;
    });
}

bool hasInstanceExtension(const char* name) {
    uint32_t count = 0;
    if (vkEnumerateInstanceExtensionProperties(nullptr, &count, nullptr) != VK_SUCCESS) {
        return false;
    }
    std::vector<VkExtensionProperties> extensions(count);
    if (vkEnumerateInstanceExtensionProperties(nullptr, &count, extensions.data()) != VK_SUCCESS) {
        return false;
    }
    return std::any_of(extensions.begin(), extensions.end(),
                       [&](const VkExtensionProperties& extension) {
                           return std::strcmp(extension.extensionName, name) == 0;
                       });
}

bool hasDeviceExtension(VkPhysicalDevice physical, const char* name) {
    uint32_t count = 0;
    if (vkEnumerateDeviceExtensionProperties(physical, nullptr, &count, nullptr) != VK_SUCCESS) {
        return false;
    }
    std::vector<VkExtensionProperties> extensions(count);
    if (vkEnumerateDeviceExtensionProperties(physical, nullptr, &count, extensions.data()) !=
        VK_SUCCESS) {
        return false;
    }
    return std::any_of(extensions.begin(), extensions.end(),
                       [&](const VkExtensionProperties& extension) {
                           return std::strcmp(extension.extensionName, name) == 0;
                       });
}

VkInstance createTemporaryInstance() {
    VkApplicationInfo appInfo{};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = "Event Horizon (device query)";
    appInfo.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
    appInfo.pEngineName = "event-horizon";
    appInfo.engineVersion = VK_MAKE_VERSION(1, 0, 0);
    appInfo.apiVersion = VK_API_VERSION_1_2;

    VkInstanceCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    createInfo.pApplicationInfo = &appInfo;

    VkInstance instance = VK_NULL_HANDLE;
    const VkResult result = vkCreateInstance(&createInfo, nullptr, &instance);
    if (result != VK_SUCCESS) {
        throwVkError(result, "vkCreateInstance", __FILE__, __LINE__);
    }
    return instance;
}

}  // namespace

const char* deviceTypeName(VkPhysicalDeviceType type) {
    switch (type) {
        case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU: return "discrete GPU";
        case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU: return "integrated GPU";
        case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU: return "virtual GPU";
        case VK_PHYSICAL_DEVICE_TYPE_CPU: return "software rasterizer";
        case VK_PHYSICAL_DEVICE_TYPE_OTHER: return "other";
        default: return "unknown";
    }
}

std::vector<DeviceInfo> enumerateDevices(std::string& error) {
    std::vector<DeviceInfo> result;
    VkInstance instance = VK_NULL_HANDLE;
    try {
        instance = createTemporaryInstance();
        uint32_t count = 0;
        EH_VK_CHECK(vkEnumeratePhysicalDevices(instance, &count, nullptr));
        if (count == 0) {
            error = "no Vulkan-capable physical devices found";
            vkDestroyInstance(instance, nullptr);
            return {};
        }
        std::vector<VkPhysicalDevice> devices(count);
        EH_VK_CHECK(vkEnumeratePhysicalDevices(instance, &count, devices.data()));

        for (uint32_t i = 0; i < count; ++i) {
            DeviceInfo info;
            info.index = i;
            VkPhysicalDeviceProperties properties{};
            vkGetPhysicalDeviceProperties(devices[i], &properties);
            info.name = properties.deviceName;
            info.type = properties.deviceType;
            info.vendorId = properties.vendorID;
            info.deviceId = properties.deviceID;
            info.apiVersion = properties.apiVersion;
            info.driverVersion = properties.driverVersion;

            uint32_t familyCount = 0;
            vkGetPhysicalDeviceQueueFamilyProperties(devices[i], &familyCount, nullptr);
            std::vector<VkQueueFamilyProperties> families(familyCount);
            vkGetPhysicalDeviceQueueFamilyProperties(devices[i], &familyCount, families.data());
            for (const auto& family : families) {
                if ((family.queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0 &&
                    (family.queueFlags & VK_QUEUE_COMPUTE_BIT) != 0) {
                    info.usable = true;
                    break;
                }
            }
            result.push_back(info);
        }
        vkDestroyInstance(instance, nullptr);
    } catch (...) {
        if (instance != VK_NULL_HANDLE) {
            vkDestroyInstance(instance, nullptr);
        }
        throw;
    }
    return result;
}

Context::~Context() { shutdown(); }

void Context::createInstance(const std::vector<const char*>& extensions, bool enableValidation) {
    const bool validationAvailable = hasInstanceLayer("VK_LAYER_KHRONOS_validation");
    const bool useValidation = enableValidation && validationAvailable;
    if (enableValidation && !validationAvailable) {
        EH_WARN("validation layers requested but VK_LAYER_KHRONOS_validation is not installed");
    }

    std::vector<const char*> enabledExtensions;
    for (const char* extension : extensions) {
        if (!hasInstanceExtension(extension)) {
            throwError(std::string("required Vulkan instance extension is missing: ") + extension);
        }
        enabledExtensions.push_back(extension);
    }

    debugUtilsEnabled_ = hasInstanceExtension(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    if (debugUtilsEnabled_ && (useValidation || logLevel() <= LogLevel::Debug)) {
        enabledExtensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    }

    bool portability = hasInstanceExtension(VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME);
    if (portability) {
        enabledExtensions.push_back(VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME);
    }

    VkApplicationInfo appInfo{};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = "Event Horizon";
    appInfo.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
    appInfo.pEngineName = "event-horizon";
    appInfo.engineVersion = VK_MAKE_VERSION(1, 0, 0);
    appInfo.apiVersion = VK_API_VERSION_1_2;

    VkInstanceCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    createInfo.pApplicationInfo = &appInfo;
    createInfo.enabledExtensionCount = static_cast<uint32_t>(enabledExtensions.size());
    createInfo.ppEnabledExtensionNames = enabledExtensions.data();
    if (portability) {
        createInfo.flags |= VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
    }
    if (useValidation) {
        const char* validationLayer = "VK_LAYER_KHRONOS_validation";
        createInfo.enabledLayerCount = 1;
        createInfo.ppEnabledLayerNames = &validationLayer;
    }

    EH_VK_CHECK(vkCreateInstance(&createInfo, nullptr, &instance_));

    if (debugUtilsEnabled_ && useValidation) {
        auto createMessenger = reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(
            vkGetInstanceProcAddr(instance_, "vkCreateDebugUtilsMessengerEXT"));
        if (createMessenger != nullptr) {
            VkDebugUtilsMessengerCreateInfoEXT messengerInfo{};
            messengerInfo.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
            messengerInfo.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
                                            VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
            messengerInfo.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
                                        VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                                        VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
            messengerInfo.pfnUserCallback = debugCallback;
            EH_VK_CHECK(createMessenger(instance_, &messengerInfo, nullptr, &debugMessenger_));
        }
    }
}

void Context::createDevice(VkSurfaceKHR surface, int requestedDeviceIndex) {
    uint32_t deviceCount = 0;
    EH_VK_CHECK(vkEnumeratePhysicalDevices(instance_, &deviceCount, nullptr));
    if (deviceCount == 0) {
        throwError("no Vulkan physical devices available");
    }
    std::vector<VkPhysicalDevice> devices(deviceCount);
    EH_VK_CHECK(vkEnumeratePhysicalDevices(instance_, &deviceCount, devices.data()));

    struct Candidate {
        VkPhysicalDevice device = VK_NULL_HANDLE;
        uint32_t family = 0;
        int score = -1;
        VkPhysicalDeviceProperties properties{};
        uint32_t index = 0;
    };
    std::vector<Candidate> candidates;

    for (uint32_t deviceIndex = 0; deviceIndex < deviceCount; ++deviceIndex) {
        if (requestedDeviceIndex >= 0 && static_cast<uint32_t>(requestedDeviceIndex) != deviceIndex) {
            continue;
        }
        VkPhysicalDeviceProperties properties{};
        vkGetPhysicalDeviceProperties(devices[deviceIndex], &properties);

        if (surface != VK_NULL_HANDLE &&
            !hasDeviceExtension(devices[deviceIndex], VK_KHR_SWAPCHAIN_EXTENSION_NAME)) {
            continue;
        }

        uint32_t familyCount = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(devices[deviceIndex], &familyCount, nullptr);
        std::vector<VkQueueFamilyProperties> families(familyCount);
        vkGetPhysicalDeviceQueueFamilyProperties(devices[deviceIndex], &familyCount,
                                                 families.data());

        int bestFamily = -1;
        for (uint32_t familyIndex = 0; familyIndex < familyCount; ++familyIndex) {
            const VkQueueFlags flags = families[familyIndex].queueFlags;
            if ((flags & VK_QUEUE_GRAPHICS_BIT) == 0 || (flags & VK_QUEUE_COMPUTE_BIT) == 0) {
                continue;
            }
            if (surface != VK_NULL_HANDLE) {
                VkBool32 presentSupport = VK_FALSE;
                EH_VK_CHECK(vkGetPhysicalDeviceSurfaceSupportKHR(devices[deviceIndex], familyIndex,
                                                                 surface, &presentSupport));
                if (presentSupport == VK_FALSE) {
                    continue;
                }
            }
            bestFamily = static_cast<int>(familyIndex);
            break;
        }
        if (bestFamily < 0) {
            continue;
        }

        Candidate candidate;
        candidate.device = devices[deviceIndex];
        candidate.family = static_cast<uint32_t>(bestFamily);
        candidate.properties = properties;
        candidate.index = deviceIndex;
        candidate.score = 100;
        if (properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) {
            candidate.score += 1000;
        } else if (properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) {
            candidate.score += 500;
        } else if (properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU) {
            candidate.score += 100;
        }
        candidate.score += static_cast<int>(properties.limits.maxComputeSharedMemorySize / 16384);
        candidates.push_back(candidate);
    }

    if (candidates.empty()) {
        if (requestedDeviceIndex >= 0) {
            throwError("requested Vulkan device " + std::to_string(requestedDeviceIndex) +
                       " is unavailable or does not support the required queues/extensions");
        }
        throwError("no Vulkan device supports graphics+compute" +
                   std::string(surface != VK_NULL_HANDLE ? " and presentation" : ""));
    }

    const Candidate* selected = &candidates[0];
    for (const auto& candidate : candidates) {
        if (candidate.score > selected->score) {
            selected = &candidate;
        }
    }

    physicalDevice_ = selected->device;
    queueFamily_ = selected->family;
    properties_ = selected->properties;

    const float priority = 1.0f;
    VkDeviceQueueCreateInfo queueInfo{};
    queueInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    queueInfo.queueFamilyIndex = queueFamily_;
    queueInfo.queueCount = 1;
    queueInfo.pQueuePriorities = &priority;

    std::vector<const char*> deviceExtensions;
    if (surface != VK_NULL_HANDLE) {
        deviceExtensions.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
    }

    VkPhysicalDeviceFeatures features{};
    VkDeviceCreateInfo deviceInfo{};
    deviceInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    deviceInfo.queueCreateInfoCount = 1;
    deviceInfo.pQueueCreateInfos = &queueInfo;
    deviceInfo.enabledExtensionCount = static_cast<uint32_t>(deviceExtensions.size());
    deviceInfo.ppEnabledExtensionNames = deviceExtensions.data();
    deviceInfo.pEnabledFeatures = &features;

    EH_VK_CHECK(vkCreateDevice(physicalDevice_, &deviceInfo, nullptr, &device_));
    vkGetDeviceQueue(device_, queueFamily_, 0, &queue_);

    VkCommandPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    poolInfo.queueFamilyIndex = queueFamily_;
    EH_VK_CHECK(vkCreateCommandPool(device_, &poolInfo, nullptr, &commandPool_));

    EH_INFO("Vulkan device %u: %s (%s), API %s, queue family %u", selected->index,
            properties_.deviceName, deviceTypeName(properties_.deviceType),
            apiVersionString(properties_.apiVersion).c_str(), queueFamily_);
}

void Context::waitIdle() const {
    if (device_ != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(device_);
    }
}

void Context::submitOneShot(const std::function<void(VkCommandBuffer)>& record) {
    VkCommandBufferAllocateInfo allocateInfo{};
    allocateInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocateInfo.commandPool = commandPool_;
    allocateInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocateInfo.commandBufferCount = 1;

    VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
    EH_VK_CHECK(vkAllocateCommandBuffers(device_, &allocateInfo, &commandBuffer));

    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    EH_VK_CHECK(vkBeginCommandBuffer(commandBuffer, &beginInfo));
    record(commandBuffer);
    EH_VK_CHECK(vkEndCommandBuffer(commandBuffer));

    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer;
    EH_VK_CHECK(vkQueueSubmit(queue_, 1, &submitInfo, VK_NULL_HANDLE));
    EH_VK_CHECK(vkQueueWaitIdle(queue_));
    vkFreeCommandBuffers(device_, commandPool_, 1, &commandBuffer);
}

void Context::shutdown() {
    if (device_ != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(device_);
        if (commandPool_ != VK_NULL_HANDLE) {
            vkDestroyCommandPool(device_, commandPool_, nullptr);
            commandPool_ = VK_NULL_HANDLE;
        }
        vkDestroyDevice(device_, nullptr);
        device_ = VK_NULL_HANDLE;
        queue_ = VK_NULL_HANDLE;
        physicalDevice_ = VK_NULL_HANDLE;
    }
    if (instance_ != VK_NULL_HANDLE) {
        if (debugMessenger_ != VK_NULL_HANDLE) {
            auto destroyMessenger = reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(
                vkGetInstanceProcAddr(instance_, "vkDestroyDebugUtilsMessengerEXT"));
            if (destroyMessenger != nullptr) {
                destroyMessenger(instance_, debugMessenger_, nullptr);
            }
            debugMessenger_ = VK_NULL_HANDLE;
        }
        vkDestroyInstance(instance_, nullptr);
        instance_ = VK_NULL_HANDLE;
    }
}

}  // namespace eh::vk

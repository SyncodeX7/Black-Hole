#pragma once

#include <vulkan/vulkan.h>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "core/config.hpp"
#include "physics/camera.hpp"
#include "vk/vk_common.hpp"

namespace eh::vk {

class Context;
class Swapchain;

enum class FrameStatus { Ok, OutOfDate };

struct RendererOptions {
    VkFormat targetFormat = VK_FORMAT_B8G8R8A8_UNORM;
    uint32_t renderWidth = 1280;
    uint32_t renderHeight = 720;
    bool headless = false;
};

class Renderer {
public:
    Renderer() = default;
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    void init(Context& context, const Config& config, const RendererOptions& options);
    void shutdown();

    void setScene(const Camera& camera, const Config& config);
    void attachSwapchain(const Swapchain& swapchain);
    void resize(uint32_t width, uint32_t height);

    /// Integrate `sampleCount` samples, accumulate into the HDR buffer, and
    /// present the resolved image. Pass sampleCount = 0 to re-present only.
    FrameStatus drawFrame(uint32_t sampleStart, uint32_t sampleCount, uint32_t totalSamples,
                          Swapchain& swapchain);
    /// Accumulate without presenting (headless mode).
    void accumulate(uint32_t sampleStart, uint32_t sampleCount);
    /// Resolve the current accumulation to a PNG.
    void readback(const std::string& path, uint32_t totalSamples);

    uint32_t width() const { return renderWidth_; }
    uint32_t height() const { return renderHeight_; }
    VkFormat targetFormat() const { return targetFormat_; }

private:
    struct SceneUniforms {
        float camPos[4];
        float camRight[4];
        float camUp[4];
        float camFwd[4];
        float diskParams[4];
        float diskOptics[4];
        float renderParams[4];
        float flags[4];
    };

    struct Frame {
        VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
        AllocatedBuffer uniformBuffer;
        VkDescriptorSet computeSet = VK_NULL_HANDLE;
        VkDescriptorSet displaySet = VK_NULL_HANDLE;
        VkFence fence = VK_NULL_HANDLE;
        VkSemaphore imageAvailable = VK_NULL_HANDLE;
        VkSemaphore renderFinished = VK_NULL_HANDLE;
    };

    void createRenderPasses();
    void createDescriptorLayouts();
    void createDescriptorPoolAndSets();
    void createPipelines();
    void createAccumulationImage();
    void createFrameResources();
    void createBlackbodyBuffer();
    void createSampler();
    void createSwapchainFramebuffers();
    void updateDescriptors();
    void updateUniforms(uint32_t frameIndex);
    void recordCompute(VkCommandBuffer commandBuffer, uint32_t frameIndex, uint32_t sampleStart,
                       uint32_t sampleCount);
    void recordDisplay(VkCommandBuffer commandBuffer, uint32_t frameIndex, VkRenderPass renderPass,
                       VkFramebuffer framebuffer, VkExtent2D extent, uint32_t totalSamples);
    void recordBarrier(VkCommandBuffer commandBuffer, VkPipelineStageFlags srcStage,
                       VkAccessFlags srcAccess, VkPipelineStageFlags dstStage,
                       VkAccessFlags dstAccess);

    Context* context_ = nullptr;
    Config config_;
    Camera camera_;
    RendererOptions options_;
    VkFormat targetFormat_ = VK_FORMAT_B8G8R8A8_UNORM;
    uint32_t renderWidth_ = 0;
    uint32_t renderHeight_ = 0;

    std::array<Frame, 2> frames_{};
    uint32_t frameIndex_ = 0;

    AllocatedImage accumulation_;
    AllocatedBuffer blackbodyBuffer_;

    VkSampler sampler_ = VK_NULL_HANDLE;
    VkRenderPass presentRenderPass_ = VK_NULL_HANDLE;
    VkRenderPass readbackRenderPass_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout computeSetLayout_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout displaySetLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool descriptorPool_ = VK_NULL_HANDLE;
    VkPipelineLayout computePipelineLayout_ = VK_NULL_HANDLE;
    VkPipelineLayout displayPipelineLayout_ = VK_NULL_HANDLE;
    VkPipeline computePipeline_ = VK_NULL_HANDLE;
    VkPipeline displayPipeline_ = VK_NULL_HANDLE;
    VkShaderModule computeShader_ = VK_NULL_HANDLE;
    VkShaderModule vertexShader_ = VK_NULL_HANDLE;
    VkShaderModule fragmentShader_ = VK_NULL_HANDLE;
    VkSwapchainKHR attachedSwapchain_ = VK_NULL_HANDLE;
    std::vector<VkFramebuffer> swapchainFramebuffers_;
};

}  // namespace eh::vk

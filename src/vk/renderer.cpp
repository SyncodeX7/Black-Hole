#include "vk/renderer.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <stdexcept>
#include <vector>

#include "core/log.hpp"
#include "physics/blackbody.hpp"
#include "render/image.hpp"
#include "vk/context.hpp"
#include "vk/embedded_shaders.hpp"
#include "vk/swapchain.hpp"

namespace eh::vk {
namespace {

struct ComputePushConstants {
    uint32_t sampleStart = 0;
    uint32_t sampleCount = 0;
    uint32_t seed = 0;
    uint32_t reserved = 0;
};

struct DisplayPushConstants {
    float exposure = 1.0f;
    float invSamples = 1.0f;
    float width = 0.0f;
    float height = 0.0f;
};

VkShaderModule createShaderModule(VkDevice device, const shaders::Spirv& spirv) {
    if (spirv.data == nullptr || spirv.size == 0 || spirv.size % 4 != 0) {
        throwError("invalid embedded SPIR-V module");
    }
    VkShaderModuleCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    createInfo.codeSize = spirv.size;
    createInfo.pCode = reinterpret_cast<const uint32_t*>(spirv.data);
    VkShaderModule module = VK_NULL_HANDLE;
    EH_VK_CHECK(vkCreateShaderModule(device, &createInfo, nullptr, &module));
    return module;
}

VkAttachmentDescription colorAttachment(VkFormat format, VkImageLayout finalLayout) {
    VkAttachmentDescription attachment{};
    attachment.format = format;
    attachment.samples = VK_SAMPLE_COUNT_1_BIT;
    attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    attachment.finalLayout = finalLayout;
    return attachment;
}

VkRenderPass createRenderPass(VkDevice device, VkFormat format, VkImageLayout finalLayout) {
    VkAttachmentDescription attachment = colorAttachment(format, finalLayout);
    VkAttachmentReference reference{};
    reference.attachment = 0;
    reference.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &reference;

    std::array<VkSubpassDependency, 2> dependencies{};
    dependencies[0].srcSubpass = VK_SUBPASS_EXTERNAL;
    dependencies[0].dstSubpass = 0;
    dependencies[0].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependencies[0].dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependencies[0].srcAccessMask = 0;
    dependencies[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

    dependencies[1].srcSubpass = 0;
    dependencies[1].dstSubpass = VK_SUBPASS_EXTERNAL;
    dependencies[1].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependencies[1].dstStageMask = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
    dependencies[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    dependencies[1].dstAccessMask = 0;

    VkRenderPassCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    createInfo.attachmentCount = 1;
    createInfo.pAttachments = &attachment;
    createInfo.subpassCount = 1;
    createInfo.pSubpasses = &subpass;
    createInfo.dependencyCount = static_cast<uint32_t>(dependencies.size());
    createInfo.pDependencies = dependencies.data();

    VkRenderPass renderPass = VK_NULL_HANDLE;
    EH_VK_CHECK(vkCreateRenderPass(device, &createInfo, nullptr, &renderPass));
    return renderPass;
}

}  // namespace

Renderer::~Renderer() { shutdown(); }

void Renderer::init(Context& context, const Config& config, const RendererOptions& options) {
    context_ = &context;
    config_ = config;
    camera_ = Camera::fromOrbit(config.camera);
    options_ = options;
    targetFormat_ = options.targetFormat;
    renderWidth_ = options.renderWidth;
    renderHeight_ = options.renderHeight;

    if (renderWidth_ < 1 || renderHeight_ < 1) {
        throwError("invalid render dimensions");
    }

    VkFormatProperties formatProperties{};
    vkGetPhysicalDeviceFormatProperties(context.physicalDevice(),
                                        VK_FORMAT_R32G32B32A32_SFLOAT, &formatProperties);
    const VkFormatFeatureFlags required =
        VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
    if ((formatProperties.optimalTilingFeatures & required) != required) {
        throwError("device does not support rgba32f storage images required by the renderer");
    }

    createRenderPasses();
    createDescriptorLayouts();
    createSampler();
    createBlackbodyBuffer();
    createFrameResources();
    createAccumulationImage();
    createDescriptorPoolAndSets();
    createPipelines();
    updateDescriptors();

    EH_INFO("renderer: %ux%u internal, %u spp target, %u spp/dispatch", renderWidth_, renderHeight_,
            config_.render.samples, config_.render.batch);
}

void Renderer::shutdown() {
    if (context_ == nullptr) {
        return;
    }
    VkDevice device = context_->device();
    context_->waitIdle();

    for (VkFramebuffer framebuffer : swapchainFramebuffers_) {
        vkDestroyFramebuffer(device, framebuffer, nullptr);
    }
    swapchainFramebuffers_.clear();
    attachedSwapchain_ = VK_NULL_HANDLE;

    if (computePipeline_ != VK_NULL_HANDLE) {
        vkDestroyPipeline(device, computePipeline_, nullptr);
        computePipeline_ = VK_NULL_HANDLE;
    }
    if (displayPipeline_ != VK_NULL_HANDLE) {
        vkDestroyPipeline(device, displayPipeline_, nullptr);
        displayPipeline_ = VK_NULL_HANDLE;
    }
    if (computePipelineLayout_ != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(device, computePipelineLayout_, nullptr);
        computePipelineLayout_ = VK_NULL_HANDLE;
    }
    if (displayPipelineLayout_ != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(device, displayPipelineLayout_, nullptr);
        displayPipelineLayout_ = VK_NULL_HANDLE;
    }
    if (computeShader_ != VK_NULL_HANDLE) {
        vkDestroyShaderModule(device, computeShader_, nullptr);
        computeShader_ = VK_NULL_HANDLE;
    }
    if (vertexShader_ != VK_NULL_HANDLE) {
        vkDestroyShaderModule(device, vertexShader_, nullptr);
        vertexShader_ = VK_NULL_HANDLE;
    }
    if (fragmentShader_ != VK_NULL_HANDLE) {
        vkDestroyShaderModule(device, fragmentShader_, nullptr);
        fragmentShader_ = VK_NULL_HANDLE;
    }
    if (descriptorPool_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(device, descriptorPool_, nullptr);
        descriptorPool_ = VK_NULL_HANDLE;
    }
    if (sampler_ != VK_NULL_HANDLE) {
        vkDestroySampler(device, sampler_, nullptr);
        sampler_ = VK_NULL_HANDLE;
    }
    if (presentRenderPass_ != VK_NULL_HANDLE) {
        vkDestroyRenderPass(device, presentRenderPass_, nullptr);
        presentRenderPass_ = VK_NULL_HANDLE;
    }
    if (readbackRenderPass_ != VK_NULL_HANDLE) {
        vkDestroyRenderPass(device, readbackRenderPass_, nullptr);
        readbackRenderPass_ = VK_NULL_HANDLE;
    }
    if (computeSetLayout_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorSetLayout(device, computeSetLayout_, nullptr);
        computeSetLayout_ = VK_NULL_HANDLE;
    }
    if (displaySetLayout_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorSetLayout(device, displaySetLayout_, nullptr);
        displaySetLayout_ = VK_NULL_HANDLE;
    }

    destroyImage(device, accumulation_);
    destroyBuffer(device, blackbodyBuffer_);

    for (auto& frame : frames_) {
        if (frame.commandBuffer != VK_NULL_HANDLE) {
            vkFreeCommandBuffers(device, context_->commandPool(), 1, &frame.commandBuffer);
            frame.commandBuffer = VK_NULL_HANDLE;
        }
        destroyBuffer(device, frame.uniformBuffer);
        if (frame.fence != VK_NULL_HANDLE) {
            vkDestroyFence(device, frame.fence, nullptr);
            frame.fence = VK_NULL_HANDLE;
        }
        if (frame.imageAvailable != VK_NULL_HANDLE) {
            vkDestroySemaphore(device, frame.imageAvailable, nullptr);
            frame.imageAvailable = VK_NULL_HANDLE;
        }
        if (frame.renderFinished != VK_NULL_HANDLE) {
            vkDestroySemaphore(device, frame.renderFinished, nullptr);
            frame.renderFinished = VK_NULL_HANDLE;
        }
    }
    context_ = nullptr;
}

void Renderer::createRenderPasses() {
    presentRenderPass_ = createRenderPass(context_->device(), targetFormat_,
                                          VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
    readbackRenderPass_ = createRenderPass(context_->device(), targetFormat_,
                                           VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
}

void Renderer::createDescriptorLayouts() {
    VkDescriptorSetLayoutBinding computeBindings[3]{};
    computeBindings[0].binding = 0;
    computeBindings[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    computeBindings[0].descriptorCount = 1;
    computeBindings[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    computeBindings[1].binding = 1;
    computeBindings[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    computeBindings[1].descriptorCount = 1;
    computeBindings[1].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    computeBindings[2].binding = 2;
    computeBindings[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    computeBindings[2].descriptorCount = 1;
    computeBindings[2].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

    VkDescriptorSetLayoutCreateInfo computeLayoutInfo{};
    computeLayoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    computeLayoutInfo.bindingCount = 3;
    computeLayoutInfo.pBindings = computeBindings;
    EH_VK_CHECK(vkCreateDescriptorSetLayout(context_->device(), &computeLayoutInfo, nullptr,
                                            &computeSetLayout_));

    VkDescriptorSetLayoutBinding displayBinding{};
    displayBinding.binding = 0;
    displayBinding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    displayBinding.descriptorCount = 1;
    displayBinding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    VkDescriptorSetLayoutCreateInfo displayLayoutInfo{};
    displayLayoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    displayLayoutInfo.bindingCount = 1;
    displayLayoutInfo.pBindings = &displayBinding;
    EH_VK_CHECK(vkCreateDescriptorSetLayout(context_->device(), &displayLayoutInfo, nullptr,
                                            &displaySetLayout_));
}

void Renderer::createSampler() {
    VkSamplerCreateInfo samplerInfo{};
    samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    samplerInfo.magFilter = VK_FILTER_LINEAR;
    samplerInfo.minFilter = VK_FILTER_LINEAR;
    samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.anisotropyEnable = VK_FALSE;
    samplerInfo.maxAnisotropy = 1.0f;
    samplerInfo.compareEnable = VK_FALSE;
    samplerInfo.minLod = 0.0f;
    samplerInfo.maxLod = 0.0f;
    samplerInfo.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_BLACK;
    EH_VK_CHECK(vkCreateSampler(context_->device(), &samplerInfo, nullptr, &sampler_));
}

void Renderer::createBlackbodyBuffer() {
    const auto& lut = blackbodyLut();
    const VkDeviceSize size = static_cast<VkDeviceSize>(lut.size()) * sizeof(float) * 4;
    blackbodyBuffer_ =
        createBuffer(context_->physicalDevice(), context_->device(), size,
                     VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                     VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    auto* data = static_cast<float*>(blackbodyBuffer_.mapped);
    for (size_t i = 0; i < lut.size(); ++i) {
        data[i * 4 + 0] = lut[i].x;
        data[i * 4 + 1] = lut[i].y;
        data[i * 4 + 2] = lut[i].z;
        data[i * 4 + 3] = 1.0f;
    }
}

void Renderer::createFrameResources() {
    VkDevice device = context_->device();
    for (uint32_t i = 0; i < frames_.size(); ++i) {
        Frame& frame = frames_[i];
        frame.uniformBuffer =
            createBuffer(context_->physicalDevice(), device, sizeof(SceneUniforms),
                         VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                         VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                             VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

        VkCommandBufferAllocateInfo allocateInfo{};
        allocateInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocateInfo.commandPool = context_->commandPool();
        allocateInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocateInfo.commandBufferCount = 1;
        EH_VK_CHECK(vkAllocateCommandBuffers(device, &allocateInfo, &frame.commandBuffer));

        VkFenceCreateInfo fenceInfo{};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        EH_VK_CHECK(vkCreateFence(device, &fenceInfo, nullptr, &frame.fence));

        VkSemaphoreCreateInfo semaphoreInfo{};
        semaphoreInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        EH_VK_CHECK(vkCreateSemaphore(device, &semaphoreInfo, nullptr, &frame.imageAvailable));
        EH_VK_CHECK(vkCreateSemaphore(device, &semaphoreInfo, nullptr, &frame.renderFinished));
    }
}

void Renderer::createAccumulationImage() {
    accumulation_ = createImage(context_->physicalDevice(), context_->device(),
                                {renderWidth_, renderHeight_}, VK_FORMAT_R32G32B32A32_SFLOAT,
                                VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                                VK_IMAGE_ASPECT_COLOR_BIT);

    context_->submitOneShot([&](VkCommandBuffer commandBuffer) {
        VkImageMemoryBarrier barrier{};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        barrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = accumulation_.image;
        barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        barrier.srcAccessMask = 0;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
        vkCmdPipelineBarrier(commandBuffer, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                             VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
                                 VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &barrier);
    });
}

void Renderer::createDescriptorPoolAndSets() {
    std::array<VkDescriptorPoolSize, 4> poolSizes{};
    poolSizes[0] = {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 2};
    poolSizes[1] = {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 2};
    poolSizes[2] = {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2};
    poolSizes[3] = {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2};

    VkDescriptorPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.maxSets = 4;
    poolInfo.poolSizeCount = static_cast<uint32_t>(poolSizes.size());
    poolInfo.pPoolSizes = poolSizes.data();
    EH_VK_CHECK(
        vkCreateDescriptorPool(context_->device(), &poolInfo, nullptr, &descriptorPool_));

    for (Frame& frame : frames_) {
        VkDescriptorSetAllocateInfo allocateInfo{};
        allocateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        allocateInfo.descriptorPool = descriptorPool_;
        allocateInfo.descriptorSetCount = 1;

        allocateInfo.pSetLayouts = &computeSetLayout_;
        EH_VK_CHECK(vkAllocateDescriptorSets(context_->device(), &allocateInfo,
                                             &frame.computeSet));
        allocateInfo.pSetLayouts = &displaySetLayout_;
        EH_VK_CHECK(vkAllocateDescriptorSets(context_->device(), &allocateInfo,
                                             &frame.displaySet));
    }
}

void Renderer::createPipelines() {
    VkDevice device = context_->device();
    computeShader_ = createShaderModule(device, shaders::blackholeCompute());
    vertexShader_ = createShaderModule(device, shaders::tonemapVertex());
    fragmentShader_ = createShaderModule(device, shaders::tonemapFragment());

    VkPushConstantRange computePush{};
    computePush.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    computePush.offset = 0;
    computePush.size = sizeof(ComputePushConstants);

    VkPipelineLayoutCreateInfo computeLayoutInfo{};
    computeLayoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    computeLayoutInfo.setLayoutCount = 1;
    computeLayoutInfo.pSetLayouts = &computeSetLayout_;
    computeLayoutInfo.pushConstantRangeCount = 1;
    computeLayoutInfo.pPushConstantRanges = &computePush;
    EH_VK_CHECK(vkCreatePipelineLayout(device, &computeLayoutInfo, nullptr,
                                       &computePipelineLayout_));

    VkComputePipelineCreateInfo computeInfo{};
    computeInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    computeInfo.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    computeInfo.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    computeInfo.stage.module = computeShader_;
    computeInfo.stage.pName = "main";
    computeInfo.layout = computePipelineLayout_;
    EH_VK_CHECK(vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &computeInfo, nullptr,
                                         &computePipeline_));

    VkPushConstantRange displayPush{};
    displayPush.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    displayPush.offset = 0;
    displayPush.size = sizeof(DisplayPushConstants);

    VkPipelineLayoutCreateInfo displayLayoutInfo{};
    displayLayoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    displayLayoutInfo.setLayoutCount = 1;
    displayLayoutInfo.pSetLayouts = &displaySetLayout_;
    displayLayoutInfo.pushConstantRangeCount = 1;
    displayLayoutInfo.pPushConstantRanges = &displayPush;
    EH_VK_CHECK(vkCreatePipelineLayout(device, &displayLayoutInfo, nullptr,
                                       &displayPipelineLayout_));

    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vertexShader_;
    stages[0].pName = "main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = fragmentShader_;
    stages[1].pName = "main";

    VkPipelineVertexInputStateCreateInfo vertexInput{};
    vertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;

    VkPipelineInputAssemblyStateCreateInfo inputAssembly{};
    inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkPipelineViewportStateCreateInfo viewportState{};
    viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewportState.viewportCount = 1;
    viewportState.scissorCount = 1;

    VkPipelineRasterizationStateCreateInfo rasterizer{};
    rasterizer.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rasterizer.polygonMode = VK_POLYGON_MODE_FILL;
    rasterizer.cullMode = VK_CULL_MODE_NONE;
    rasterizer.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rasterizer.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo multisample{};
    multisample.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineColorBlendAttachmentState blendAttachment{};
    blendAttachment.blendEnable = VK_FALSE;
    blendAttachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                                     VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;

    VkPipelineColorBlendStateCreateInfo colorBlend{};
    colorBlend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    colorBlend.attachmentCount = 1;
    colorBlend.pAttachments = &blendAttachment;

    const VkDynamicState dynamicStates[] = {VK_DYNAMIC_STATE_VIEWPORT,
                                            VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamicState{};
    dynamicState.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamicState.dynamicStateCount = 2;
    dynamicState.pDynamicStates = dynamicStates;

    VkGraphicsPipelineCreateInfo graphicsInfo{};
    graphicsInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    graphicsInfo.stageCount = 2;
    graphicsInfo.pStages = stages;
    graphicsInfo.pVertexInputState = &vertexInput;
    graphicsInfo.pInputAssemblyState = &inputAssembly;
    graphicsInfo.pViewportState = &viewportState;
    graphicsInfo.pRasterizationState = &rasterizer;
    graphicsInfo.pMultisampleState = &multisample;
    graphicsInfo.pColorBlendState = &colorBlend;
    graphicsInfo.pDynamicState = &dynamicState;
    graphicsInfo.layout = displayPipelineLayout_;
    graphicsInfo.renderPass = presentRenderPass_;
    graphicsInfo.subpass = 0;
    EH_VK_CHECK(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &graphicsInfo, nullptr,
                                          &displayPipeline_));
}

void Renderer::updateDescriptors() {
    VkDevice device = context_->device();
    std::vector<VkWriteDescriptorSet> writes;

    for (Frame& frame : frames_) {
        VkDescriptorBufferInfo uniformInfo{};
        uniformInfo.buffer = frame.uniformBuffer.buffer;
        uniformInfo.offset = 0;
        uniformInfo.range = sizeof(SceneUniforms);

        VkDescriptorImageInfo storageImage{};
        storageImage.sampler = VK_NULL_HANDLE;
        storageImage.imageView = accumulation_.view;
        storageImage.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

        VkDescriptorBufferInfo lutInfo{};
        lutInfo.buffer = blackbodyBuffer_.buffer;
        lutInfo.offset = 0;
        lutInfo.range = VK_WHOLE_SIZE;

        VkWriteDescriptorSet uboWrite{};
        uboWrite.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        uboWrite.dstSet = frame.computeSet;
        uboWrite.dstBinding = 0;
        uboWrite.descriptorCount = 1;
        uboWrite.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        uboWrite.pBufferInfo = &uniformInfo;
        writes.push_back(uboWrite);

        VkWriteDescriptorSet imageWrite{};
        imageWrite.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        imageWrite.dstSet = frame.computeSet;
        imageWrite.dstBinding = 1;
        imageWrite.descriptorCount = 1;
        imageWrite.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        imageWrite.pImageInfo = &storageImage;
        writes.push_back(imageWrite);

        VkWriteDescriptorSet lutWrite{};
        lutWrite.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        lutWrite.dstSet = frame.computeSet;
        lutWrite.dstBinding = 2;
        lutWrite.descriptorCount = 1;
        lutWrite.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        lutWrite.pBufferInfo = &lutInfo;
        writes.push_back(lutWrite);

        VkDescriptorImageInfo displayImage{};
        displayImage.sampler = sampler_;
        displayImage.imageView = accumulation_.view;
        displayImage.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

        VkWriteDescriptorSet displayWrite{};
        displayWrite.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        displayWrite.dstSet = frame.displaySet;
        displayWrite.dstBinding = 0;
        displayWrite.descriptorCount = 1;
        displayWrite.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        displayWrite.pImageInfo = &displayImage;
        writes.push_back(displayWrite);
    }

    vkUpdateDescriptorSets(device, static_cast<uint32_t>(writes.size()), writes.data(), 0,
                           nullptr);
}

void Renderer::updateUniforms(uint32_t frameIndex) {
    SceneUniforms uniforms{};
    const Vec3d& position = camera_.position;
    uniforms.camPos[0] = static_cast<float>(position.x);
    uniforms.camPos[1] = static_cast<float>(position.y);
    uniforms.camPos[2] = static_cast<float>(position.z);
    uniforms.camPos[3] = static_cast<float>(kSchwarzschildRadius);

    uniforms.camRight[0] = static_cast<float>(camera_.right.x);
    uniforms.camRight[1] = static_cast<float>(camera_.right.y);
    uniforms.camRight[2] = static_cast<float>(camera_.right.z);
    uniforms.camRight[3] = static_cast<float>(camera_.tanHalfFov);

    uniforms.camUp[0] = static_cast<float>(camera_.up.x);
    uniforms.camUp[1] = static_cast<float>(camera_.up.y);
    uniforms.camUp[2] = static_cast<float>(camera_.up.z);
    uniforms.camUp[3] = static_cast<float>(renderWidth_) / static_cast<float>(renderHeight_);

    uniforms.camFwd[0] = static_cast<float>(camera_.forward.x);
    uniforms.camFwd[1] = static_cast<float>(camera_.forward.y);
    uniforms.camFwd[2] = static_cast<float>(camera_.forward.z);
    uniforms.camFwd[3] = 0.0f;

    uniforms.diskParams[0] = static_cast<float>(config_.disk.innerRadius);
    uniforms.diskParams[1] = static_cast<float>(config_.disk.outerRadius);
    uniforms.diskParams[2] = static_cast<float>(config_.disk.thickness);
    uniforms.diskParams[3] = static_cast<float>(config_.disk.opacity);

    uniforms.diskOptics[0] = static_cast<float>(config_.disk.peakTemperature);
    uniforms.diskOptics[1] = static_cast<float>(kTemperatureReference);
    uniforms.diskOptics[2] = static_cast<float>(config_.disk.brightness);
    uniforms.diskOptics[3] = static_cast<float>(config_.disk.doppler);

    uniforms.renderParams[0] = static_cast<float>(renderWidth_);
    uniforms.renderParams[1] = static_cast<float>(renderHeight_);
    uniforms.renderParams[2] = config_.render.stepScale;
    uniforms.renderParams[3] = static_cast<float>(config_.render.maxSteps);

    const double escapeRadius =
        std::max({100.0, 2.5 * length(camera_.position), 4.0 * config_.disk.outerRadius});
    uniforms.flags[0] = config_.render.disk ? 1.0f : 0.0f;
    uniforms.flags[1] = config_.render.stars ? 1.0f : 0.0f;
    uniforms.flags[2] = static_cast<float>(escapeRadius);
    uniforms.flags[3] = 1.0f;

    std::memcpy(frames_[frameIndex].uniformBuffer.mapped, &uniforms, sizeof(uniforms));
}

void Renderer::setScene(const Camera& camera, const Config& config) {
    camera_ = camera;
    config_ = config;
}

void Renderer::resize(uint32_t width, uint32_t height) {
    if (width == renderWidth_ && height == renderHeight_) {
        return;
    }
    context_->waitIdle();
    renderWidth_ = std::max(width, 1u);
    renderHeight_ = std::max(height, 1u);
    destroyImage(context_->device(), accumulation_);
    createAccumulationImage();
    updateDescriptors();
    EH_INFO("render target resized to %ux%u", renderWidth_, renderHeight_);
}

void Renderer::attachSwapchain(const Swapchain& swapchain) {
    if (swapchain.format() != targetFormat_) {
        throwError("swapchain format changed; restart the viewer");
    }
    context_->waitIdle();
    for (VkFramebuffer framebuffer : swapchainFramebuffers_) {
        vkDestroyFramebuffer(context_->device(), framebuffer, nullptr);
    }
    swapchainFramebuffers_.assign(swapchain.imageCount(), VK_NULL_HANDLE);
    for (uint32_t i = 0; i < swapchain.imageCount(); ++i) {
        VkFramebufferCreateInfo framebufferInfo{};
        framebufferInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        framebufferInfo.renderPass = presentRenderPass_;
        framebufferInfo.attachmentCount = 1;
        framebufferInfo.pAttachments = &swapchain.views()[i];
        framebufferInfo.width = swapchain.extent().width;
        framebufferInfo.height = swapchain.extent().height;
        framebufferInfo.layers = 1;
        EH_VK_CHECK(vkCreateFramebuffer(context_->device(), &framebufferInfo, nullptr,
                                        &swapchainFramebuffers_[i]));
    }
    attachedSwapchain_ = swapchain.handle();
}

void Renderer::recordBarrier(VkCommandBuffer commandBuffer, VkPipelineStageFlags srcStage,
                             VkAccessFlags srcAccess, VkPipelineStageFlags dstStage,
                             VkAccessFlags dstAccess) {
    VkMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    barrier.srcAccessMask = srcAccess;
    barrier.dstAccessMask = dstAccess;
    vkCmdPipelineBarrier(commandBuffer, srcStage, dstStage, 0, 1, &barrier, 0, nullptr, 0,
                         nullptr);
}

void Renderer::recordCompute(VkCommandBuffer commandBuffer, uint32_t frameIndex,
                             uint32_t sampleStart, uint32_t sampleCount) {
    vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, computePipeline_);
    vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, computePipelineLayout_,
                            0, 1, &frames_[frameIndex].computeSet, 0, nullptr);

    ComputePushConstants push;
    push.sampleStart = sampleStart;
    push.sampleCount = sampleCount;
    push.seed = config_.render.seed;
    vkCmdPushConstants(commandBuffer, computePipelineLayout_, VK_SHADER_STAGE_COMPUTE_BIT, 0,
                       sizeof(push), &push);

    const uint32_t groupsX = (renderWidth_ + 7) / 8;
    const uint32_t groupsY = (renderHeight_ + 7) / 8;
    vkCmdDispatch(commandBuffer, groupsX, groupsY, 1);

    recordBarrier(commandBuffer, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                  VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                  VK_ACCESS_SHADER_READ_BIT);
}

void Renderer::recordDisplay(VkCommandBuffer commandBuffer, uint32_t frameIndex,
                             VkRenderPass renderPass, VkFramebuffer framebuffer, VkExtent2D extent,
                             uint32_t totalSamples) {
    VkClearValue clear{};
    clear.color = {{0.0f, 0.0f, 0.0f, 1.0f}};

    VkRenderPassBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    beginInfo.renderPass = renderPass;
    beginInfo.framebuffer = framebuffer;
    beginInfo.renderArea = {{0, 0}, extent};
    beginInfo.clearValueCount = 1;
    beginInfo.pClearValues = &clear;
    vkCmdBeginRenderPass(commandBuffer, &beginInfo, VK_SUBPASS_CONTENTS_INLINE);

    VkViewport viewport{0.0f, 0.0f, static_cast<float>(extent.width),
                        static_cast<float>(extent.height), 0.0f, 1.0f};
    VkRect2D scissor{{0, 0}, extent};
    vkCmdSetViewport(commandBuffer, 0, 1, &viewport);
    vkCmdSetScissor(commandBuffer, 0, 1, &scissor);

    vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, displayPipeline_);
    vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                            displayPipelineLayout_, 0, 1, &frames_[frameIndex].displaySet, 0,
                            nullptr);

    DisplayPushConstants push;
    push.exposure = config_.render.exposure;
    push.invSamples = 1.0f / static_cast<float>(std::max(totalSamples, 1u));
    push.width = static_cast<float>(extent.width);
    push.height = static_cast<float>(extent.height);
    vkCmdPushConstants(commandBuffer, displayPipelineLayout_, VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                       sizeof(push), &push);

    vkCmdDraw(commandBuffer, 3, 1, 0, 0);
    vkCmdEndRenderPass(commandBuffer);
}

FrameStatus Renderer::drawFrame(uint32_t sampleStart, uint32_t sampleCount,
                                uint32_t totalSamples, Swapchain& swapchain) {
    if (swapchain.handle() != attachedSwapchain_) {
        attachSwapchain(swapchain);
    }

    Frame& frame = frames_[frameIndex_];
    VkDevice device = context_->device();
    EH_VK_CHECK(vkWaitForFences(device, 1, &frame.fence, VK_TRUE, UINT64_MAX));

    uint32_t imageIndex = 0;
    const VkResult acquire = vkAcquireNextImageKHR(device, swapchain.handle(), UINT64_MAX,
                                                   frame.imageAvailable, VK_NULL_HANDLE,
                                                   &imageIndex);
    if (acquire == VK_ERROR_OUT_OF_DATE_KHR) {
        return FrameStatus::OutOfDate;
    }
    if (acquire != VK_SUCCESS && acquire != VK_SUBOPTIMAL_KHR) {
        EH_VK_CHECK(acquire);
    }
    if (imageIndex >= swapchainFramebuffers_.size()) {
        attachSwapchain(swapchain);
    }

    EH_VK_CHECK(vkResetFences(device, 1, &frame.fence));
    updateUniforms(frameIndex_);

    EH_VK_CHECK(vkResetCommandBuffer(frame.commandBuffer, 0));
    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    EH_VK_CHECK(vkBeginCommandBuffer(frame.commandBuffer, &beginInfo));

    recordBarrier(frame.commandBuffer, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                  VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT,
                  VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                  VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT);

    if (sampleCount > 0) {
        recordCompute(frame.commandBuffer, frameIndex_, sampleStart, sampleCount);
    }

    recordDisplay(frame.commandBuffer, frameIndex_, presentRenderPass_,
                  swapchainFramebuffers_[imageIndex], swapchain.extent(), totalSamples);
    EH_VK_CHECK(vkEndCommandBuffer(frame.commandBuffer));

    VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.waitSemaphoreCount = 1;
    submitInfo.pWaitSemaphores = &frame.imageAvailable;
    submitInfo.pWaitDstStageMask = &waitStage;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &frame.commandBuffer;
    submitInfo.signalSemaphoreCount = 1;
    submitInfo.pSignalSemaphores = &frame.renderFinished;
    EH_VK_CHECK(vkQueueSubmit(context_->queue(), 1, &submitInfo, frame.fence));

    VkPresentInfoKHR presentInfo{};
    presentInfo.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    presentInfo.waitSemaphoreCount = 1;
    presentInfo.pWaitSemaphores = &frame.renderFinished;
    const VkSwapchainKHR swapchainHandle = swapchain.handle();
    presentInfo.swapchainCount = 1;
    presentInfo.pSwapchains = &swapchainHandle;
    presentInfo.pImageIndices = &imageIndex;
    const VkResult present = vkQueuePresentKHR(context_->queue(), &presentInfo);

    frameIndex_ = (frameIndex_ + 1) % static_cast<uint32_t>(frames_.size());

    if (present == VK_ERROR_OUT_OF_DATE_KHR || present == VK_SUBOPTIMAL_KHR) {
        return FrameStatus::OutOfDate;
    }
    if (present != VK_SUCCESS) {
        EH_VK_CHECK(present);
    }
    return FrameStatus::Ok;
}

void Renderer::accumulate(uint32_t sampleStart, uint32_t sampleCount) {
    Frame& frame = frames_[0];
    VkDevice device = context_->device();
    EH_VK_CHECK(vkWaitForFences(device, 1, &frame.fence, VK_TRUE, UINT64_MAX));
    EH_VK_CHECK(vkResetFences(device, 1, &frame.fence));
    updateUniforms(0);

    EH_VK_CHECK(vkResetCommandBuffer(frame.commandBuffer, 0));
    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    EH_VK_CHECK(vkBeginCommandBuffer(frame.commandBuffer, &beginInfo));

    recordBarrier(frame.commandBuffer, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                  VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT,
                  VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                  VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT);
    recordCompute(frame.commandBuffer, 0, sampleStart, sampleCount);
    EH_VK_CHECK(vkEndCommandBuffer(frame.commandBuffer));

    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &frame.commandBuffer;
    EH_VK_CHECK(vkQueueSubmit(context_->queue(), 1, &submitInfo, frame.fence));
    EH_VK_CHECK(vkWaitForFences(device, 1, &frame.fence, VK_TRUE, UINT64_MAX));
}

void Renderer::readback(const std::string& path, uint32_t totalSamples) {
    context_->waitIdle();
    updateUniforms(0);

    const VkExtent2D extent{renderWidth_, renderHeight_};
    AllocatedImage colorImage =
        createImage(context_->physicalDevice(), context_->device(), extent, targetFormat_,
                    VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                    VK_IMAGE_ASPECT_COLOR_BIT);
    AllocatedBuffer readbackBuffer =
        createBuffer(context_->physicalDevice(), context_->device(),
                     static_cast<VkDeviceSize>(extent.width) * extent.height * 4,
                     VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                     VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

    VkFramebuffer framebuffer = VK_NULL_HANDLE;
    VkFramebufferCreateInfo framebufferInfo{};
    framebufferInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    framebufferInfo.renderPass = readbackRenderPass_;
    framebufferInfo.attachmentCount = 1;
    framebufferInfo.pAttachments = &colorImage.view;
    framebufferInfo.width = extent.width;
    framebufferInfo.height = extent.height;
    framebufferInfo.layers = 1;
    EH_VK_CHECK(vkCreateFramebuffer(context_->device(), &framebufferInfo, nullptr, &framebuffer));

    context_->submitOneShot([&](VkCommandBuffer commandBuffer) {
        recordBarrier(commandBuffer, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                      VK_ACCESS_MEMORY_WRITE_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                      VK_ACCESS_MEMORY_READ_BIT);
        recordDisplay(commandBuffer, 0, readbackRenderPass_, framebuffer, extent, totalSamples);

        VkImageMemoryBarrier copyBarrier{};
        copyBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        copyBarrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        copyBarrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        copyBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        copyBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        copyBarrier.image = colorImage.image;
        copyBarrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        copyBarrier.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        copyBarrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        vkCmdPipelineBarrier(commandBuffer, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                             VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1,
                             &copyBarrier);

        VkBufferImageCopy copy{};
        copy.bufferOffset = 0;
        copy.bufferRowLength = 0;
        copy.bufferImageHeight = 0;
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy.imageOffset = {0, 0, 0};
        copy.imageExtent = {extent.width, extent.height, 1};
        vkCmdCopyImageToBuffer(commandBuffer, colorImage.image,
                               VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, readbackBuffer.buffer, 1,
                               &copy);
    });

    ImageRgba image;
    image.width = extent.width;
    image.height = extent.height;
    image.pixels.resize(static_cast<size_t>(extent.width) * extent.height * 4);
    const auto* source = static_cast<const uint8_t*>(readbackBuffer.mapped);
    if (targetFormat_ == VK_FORMAT_B8G8R8A8_UNORM) {
        for (size_t i = 0; i < image.pixels.size(); i += 4) {
            image.pixels[i + 0] = source[i + 2];
            image.pixels[i + 1] = source[i + 1];
            image.pixels[i + 2] = source[i + 0];
            image.pixels[i + 3] = 255;
        }
    } else if (targetFormat_ == VK_FORMAT_R8G8B8A8_UNORM) {
        for (size_t i = 0; i < image.pixels.size(); i += 4) {
            image.pixels[i + 0] = source[i + 0];
            image.pixels[i + 1] = source[i + 1];
            image.pixels[i + 2] = source[i + 2];
            image.pixels[i + 3] = 255;
        }
    } else {
        destroyBuffer(context_->device(), readbackBuffer);
        vkDestroyFramebuffer(context_->device(), framebuffer, nullptr);
        destroyImage(context_->device(), colorImage);
        throwError("unsupported swapchain format for PNG readback");
    }

    std::string error;
    if (!writePng(path, image, error)) {
        destroyBuffer(context_->device(), readbackBuffer);
        vkDestroyFramebuffer(context_->device(), framebuffer, nullptr);
        destroyImage(context_->device(), colorImage);
        throwError(error);
    }

    destroyBuffer(context_->device(), readbackBuffer);
    vkDestroyFramebuffer(context_->device(), framebuffer, nullptr);
    destroyImage(context_->device(), colorImage);
    EH_INFO("wrote %s (%ux%u, %u spp)", path.c_str(), extent.width, extent.height, totalSamples);
}

}  // namespace eh::vk

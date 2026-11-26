#include "application.hpp"
#include "lab3_scene.hpp"
#include "lab3_uniform_layout.hpp"
#include "texture_image.hpp"

#include <imgui.h>
#include <glm/glm.hpp>
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>

namespace application {
namespace {

using lab3::Vertex;

struct alignas(16) SceneUniforms {
    glm::mat4 model;
    glm::mat4 viewProjection;
    glm::mat4 normalMatrix;
    glm::vec4 cameraPosition;
    glm::vec4 lightDirection;
    glm::vec4 lightColorIntensity;
    glm::vec4 ambientColorIntensity;
    glm::vec4 specularShininess;
    glm::mat4 lightViewProjection;
    glm::vec4 albedoOverride;
};
static_assert(sizeof(SceneUniforms) == 352);
static_assert(offsetof(SceneUniforms, cameraPosition) == 192);
static_assert(offsetof(SceneUniforms, lightViewProjection) == 272);
static_assert(offsetof(SceneUniforms, albedoOverride) == 336);

struct Model {
    glm::vec3 position;
    glm::vec3 rotation;
    float scale;
};
const std::array<Model, 3> initialModels{{
    {{0, 0, 0}, {0, 0, 0}, 1},
    {{-2.05f, -0.35f, 1.64f}, {0, -20, 0}, 0.65f},
    {{2.05f, -0.35f, -1.64f}, {0, 20, 0}, 0.65f}
}};
std::array<Model, 3> models = initialModels;
const Model floorModel{{0, -1, 0}, {0, 0, 0}, 1};
constexpr size_t floorIndex = initialModels.size();
constexpr size_t objectCount = floorIndex + 1;
constexpr std::array<uint32_t, 6> floorIndices{0, 1, 2, 0, 2, 3};
int selectedModel = 0;

constexpr VkExtent2D shadowExtent{2048, 2048};
constexpr float defaultShadowWidth = 14.0f;
constexpr float defaultConstantBias = 2.0f;
constexpr float defaultSlopeBias = 2.0f;
constexpr glm::vec3 defaultLightDirection{0.5f, -0.6f, -0.6f};

struct ShadowMap {
    VkFormat format = VK_FORMAT_UNDEFINED;
    VkImage image = VK_NULL_HANDLE;
    VmaAllocation allocation = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkSampler sampler = VK_NULL_HANDLE;
    VkPipeline pipeline = VK_NULL_HANDLE;
    VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
};
ShadowMap shadow;
float shadowWidth = defaultShadowWidth;
float constantBias = defaultConstantBias;
float slopeBias = defaultSlopeBias;

lab3::Camera initialCamera() {
    lab3::Camera result;
    // Leave room for all three pyramids and the control panel on the left.
    result.position = result.position * 1.45f - result.right() * 1.2f;
    result.orthoHalfHeight = 4.2f;
    return result;
}

VkBuffer vertexBuffer = VK_NULL_HANDLE;
VkBuffer indexBuffer = VK_NULL_HANDLE;
VmaAllocation vertexAllocation = VK_NULL_HANDLE;
VmaAllocation indexAllocation = VK_NULL_HANDLE;
VkBuffer uniformBuffer = VK_NULL_HANDLE;
VmaAllocation uniformAllocation = VK_NULL_HANDLE;
void* uniformMapped = nullptr;
uint32_t uniformStride = 0;
VkImage textureImage = VK_NULL_HANDLE;
VmaAllocation textureAllocation = VK_NULL_HANDLE;
VkImageView textureView = VK_NULL_HANDLE;
VkSampler textureSampler = VK_NULL_HANDLE;
VkDescriptorSetLayout descriptorSetLayout = VK_NULL_HANDLE;
VkDescriptorPool descriptorPool = VK_NULL_HANDLE;
VkDescriptorSet descriptorSet = VK_NULL_HANDLE;
VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;
VkPipeline graphicsPipeline = VK_NULL_HANDLE;
uint32_t pyramidIndexCount = 0;
lab3::Camera camera = initialCamera();
float cameraSpeed = 3;
glm::vec3 lightDirection = defaultLightDirection;
glm::vec3 lightColor{1.0f, 0.95f, 0.85f};
float lightIntensity = 1;
glm::vec3 ambientColor{1};
float ambientIntensity = 0.12f;
glm::vec3 specularColor{0.9f};
float shininess = 32;

void resetScene() {
    camera = initialCamera();
    models = initialModels;
    selectedModel = 0;
    cameraSpeed = 3;
    lightDirection = defaultLightDirection;
    lightColor = {1.0f, 0.95f, 0.85f};
    lightIntensity = 1;
    ambientColor = glm::vec3(1);
    ambientIntensity = 0.12f;
    specularColor = glm::vec3(0.9f);
    shininess = 32;
    shadowWidth = defaultShadowWidth;
    constantBias = defaultConstantBias;
    slopeBias = defaultSlopeBias;
}

void check(VkResult result, const char* message) {
    if (result != VK_SUCCESS) throw std::runtime_error(message);
}

class StagingBuffer {
public:
    VkBuffer buffer = VK_NULL_HANDLE;
    VmaAllocation allocation = VK_NULL_HANDLE;

    StagingBuffer(const void* data, size_t size) {
        const auto allocator = graphics::internal::context.allocator;
        VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        info.size = size;
        info.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        VmaAllocationCreateInfo memory{};
        memory.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
        memory.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                       VMA_ALLOCATION_CREATE_MAPPED_BIT;
        memory.requiredFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
        VmaAllocationInfo mapped{};
        check(vmaCreateBuffer(allocator, &info, &memory, &buffer, &allocation, &mapped),
              "Cannot create staging buffer");
        std::memcpy(mapped.pMappedData, data, size);
        const VkResult result = vmaFlushAllocation(allocator, allocation, 0, size);
        if (result != VK_SUCCESS) {
            vmaDestroyBuffer(allocator, buffer, allocation);
            throw std::runtime_error("Cannot flush staging buffer");
        }
    }

    ~StagingBuffer() {
        vmaDestroyBuffer(graphics::internal::context.allocator, buffer, allocation);
    }
    StagingBuffer(const StagingBuffer&) = delete;
    StagingBuffer& operator=(const StagingBuffer&) = delete;
};

void submitUpload(const std::function<void(VkCommandBuffer)>& record) {
    const auto& context = graphics::internal::context;
    VkCommandPool pool = VK_NULL_HANDLE;
    VkFence fence = VK_NULL_HANDLE;
    bool submitted = false;
    try {
        VkCommandPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        poolInfo.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
        poolInfo.queueFamilyIndex = context.graphics_queue_index;
        check(vkCreateCommandPool(context.device, &poolInfo, nullptr, &pool),
              "Cannot create upload command pool");
        VkCommandBufferAllocateInfo allocate{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        allocate.commandPool = pool;
        allocate.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocate.commandBufferCount = 1;
        VkCommandBuffer command = VK_NULL_HANDLE;
        check(vkAllocateCommandBuffers(context.device, &allocate, &command),
              "Cannot allocate upload command buffer");
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        check(vkBeginCommandBuffer(command, &begin), "Cannot begin upload commands");
        record(command);
        check(vkEndCommandBuffer(command), "Cannot end upload commands");
        VkFenceCreateInfo fenceInfo{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        check(vkCreateFence(context.device, &fenceInfo, nullptr, &fence),
              "Cannot create upload fence");
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &command;
        check(vkQueueSubmit(context.graphics_queue, 1, &submit, fence), "Cannot submit upload");
        submitted = true;
        check(vkWaitForFences(context.device, 1, &fence, VK_TRUE, UINT64_MAX),
              "Cannot wait for upload");
    } catch (...) {
        if (submitted) vkDeviceWaitIdle(context.device);
        vkDestroyFence(context.device, fence, nullptr);
        vkDestroyCommandPool(context.device, pool, nullptr);
        throw;
    }
    vkDestroyFence(context.device, fence, nullptr);
    vkDestroyCommandPool(context.device, pool, nullptr);
}

void uploadBuffer(const void* data, size_t size, VkBufferUsageFlags usage,
                  VkBuffer& buffer, VmaAllocation& allocation) {
    const auto& context = graphics::internal::context;
    StagingBuffer staging(data, size);
    VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    info.size = size;
    info.usage = usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    VmaAllocationCreateInfo memory{};
    memory.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    memory.requiredFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    check(vmaCreateBuffer(context.allocator, &info, &memory, &buffer, &allocation, nullptr),
          "Cannot create device-local geometry buffer");
    submitUpload([&](VkCommandBuffer command) {
        const VkBufferCopy copy{0, 0, size};
        vkCmdCopyBuffer(command, staging.buffer, buffer, 1, &copy);
        VkBufferMemoryBarrier barrier{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = usage == VK_BUFFER_USAGE_VERTEX_BUFFER_BIT
            ? VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT : VK_ACCESS_INDEX_READ_BIT;
        barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.buffer = buffer;
        barrier.size = VK_WHOLE_SIZE;
        vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,
                             0, 0, nullptr, 1, &barrier, 0, nullptr);
    });
}

void createGeometry() {
    auto geometry = lab3::makePyramid();
    pyramidIndexCount = static_cast<uint32_t>(geometry.indices.size());
    const auto floorVertexOffset = static_cast<uint32_t>(geometry.vertices.size());
    constexpr float halfSize = 5.5f;
    const std::array<Vertex, 4> floorVertices{{
        {{-halfSize, 0, -halfSize}, {0, 1, 0}, {0, 0}},
        {{-halfSize, 0, halfSize}, {0, 1, 0}, {0, 1}},
        {{halfSize, 0, halfSize}, {0, 1, 0}, {1, 1}},
        {{halfSize, 0, -halfSize}, {0, 1, 0}, {1, 0}}
    }};
    geometry.vertices.insert(geometry.vertices.end(), floorVertices.begin(), floorVertices.end());
    for (uint32_t index : floorIndices) geometry.indices.push_back(floorVertexOffset + index);
    uploadBuffer(geometry.vertices.data(), geometry.vertices.size() * sizeof(Vertex),
                 VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, vertexBuffer, vertexAllocation);
    uploadBuffer(geometry.indices.data(), geometry.indices.size() * sizeof(uint32_t),
                 VK_BUFFER_USAGE_INDEX_BUFFER_BIT, indexBuffer, indexAllocation);
}

void createTexture() {
    const auto& context = graphics::internal::context;
    const auto image = lab3::loadTextureImage("assets/pyramid_albedo.png");
    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(context.physical_device, &properties);
    if (image.width > properties.limits.maxImageDimension2D ||
        image.height > properties.limits.maxImageDimension2D)
        throw std::runtime_error("Texture dimensions exceed the GPU limit");
    constexpr VkFormat format = VK_FORMAT_R8G8B8A8_SRGB;
    VkFormatProperties formatProperties{};
    vkGetPhysicalDeviceFormatProperties(context.physical_device, format, &formatProperties);
    const VkFormatFeatureFlags required = VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT |
        VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT | VK_FORMAT_FEATURE_TRANSFER_DST_BIT;
    if ((formatProperties.optimalTilingFeatures & required) != required)
        throw std::runtime_error("GPU does not support the required RGBA8 sRGB texture format");
    StagingBuffer staging(image.pixels.data(), image.pixels.size());
    VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    info.imageType = VK_IMAGE_TYPE_2D;
    info.format = format;
    info.extent = {image.width, image.height, 1};
    info.mipLevels = info.arrayLayers = 1;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.tiling = VK_IMAGE_TILING_OPTIMAL;
    info.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VmaAllocationCreateInfo memory{};
    memory.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    memory.requiredFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    check(vmaCreateImage(context.allocator, &info, &memory, &textureImage, &textureAllocation, nullptr),
          "Cannot create device-local texture image");
    submitUpload([&](VkCommandBuffer command) {
        VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = textureImage;
        barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &barrier);
        VkBufferImageCopy copy{};
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy.imageExtent = info.extent;
        vkCmdCopyBufferToImage(command, staging.buffer, textureImage,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
        barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &barrier);
    });
    VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    view.image = textureImage;
    view.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view.format = format;
    view.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    check(vkCreateImageView(context.device, &view, nullptr, &textureView), "Cannot create texture view");
    VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sampler.magFilter = sampler.minFilter = VK_FILTER_LINEAR;
    sampler.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sampler.maxLod = 0; // One mip level; no extra sampling effects.
    check(vkCreateSampler(context.device, &sampler, nullptr, &textureSampler), "Cannot create texture sampler");
}

void createShadowMap() {
    const auto& context = graphics::internal::context;
    constexpr VkFormatFeatureFlags2 required = VK_FORMAT_FEATURE_2_DEPTH_STENCIL_ATTACHMENT_BIT |
        VK_FORMAT_FEATURE_2_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_2_SAMPLED_IMAGE_DEPTH_COMPARISON_BIT;
    for (VkFormat format : {VK_FORMAT_D32_SFLOAT, VK_FORMAT_D16_UNORM}) {
        VkFormatProperties3 features{VK_STRUCTURE_TYPE_FORMAT_PROPERTIES_3};
        VkFormatProperties2 properties{VK_STRUCTURE_TYPE_FORMAT_PROPERTIES_2};
        properties.pNext = &features;
        vkGetPhysicalDeviceFormatProperties2(context.physical_device, format, &properties);
        if ((features.optimalTilingFeatures & required) == required) {
            shadow.format = format;
            break;
        }
    }
    if (shadow.format == VK_FORMAT_UNDEFINED)
        throw std::runtime_error("No supported shadow map depth format");

    VkImageCreateInfo image{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    image.imageType = VK_IMAGE_TYPE_2D;
    image.format = shadow.format;
    image.extent = {shadowExtent.width, shadowExtent.height, 1};
    image.mipLevels = image.arrayLayers = 1;
    image.samples = VK_SAMPLE_COUNT_1_BIT;
    image.tiling = VK_IMAGE_TILING_OPTIMAL;
    image.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    image.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    image.initialLayout = shadow.layout;
    VmaAllocationCreateInfo allocation{};
    allocation.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    allocation.requiredFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    check(vmaCreateImage(context.allocator, &image, &allocation, &shadow.image, &shadow.allocation, nullptr),
          "Cannot create shadow map image");

    VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    view.image = shadow.image;
    view.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view.format = shadow.format;
    view.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
    check(vkCreateImageView(context.device, &view, nullptr, &shadow.view), "Cannot create shadow map view");

    VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sampler.magFilter = sampler.minFilter = VK_FILTER_NEAREST;
    sampler.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampler.compareEnable = VK_TRUE;
    sampler.compareOp = VK_COMPARE_OP_LESS;
    check(vkCreateSampler(context.device, &sampler, nullptr, &shadow.sampler),
          "Cannot create shadow comparison sampler");
}

void createUniformResources() {
    const auto& context = graphics::internal::context;
    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(context.physical_device, &properties);
    if (sizeof(SceneUniforms) > properties.limits.maxUniformBufferRange)
        throw std::runtime_error("Scene uniform record exceeds the GPU limit");
    uniformStride = lab3::uniformStride(sizeof(SceneUniforms), properties.limits.minUniformBufferOffsetAlignment);
    if (uint64_t(uniformStride) * objectCount > std::numeric_limits<uint32_t>::max())
        throw std::runtime_error("Scene uniform buffer exceeds the dynamic offset limit");
    VkBufferCreateInfo buffer{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    buffer.size = VkDeviceSize(uniformStride) * objectCount;
    buffer.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
    buffer.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    VmaAllocationCreateInfo memory{};
    memory.usage = VMA_MEMORY_USAGE_AUTO;
    memory.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                   VMA_ALLOCATION_CREATE_MAPPED_BIT;
    VmaAllocationInfo allocationInfo{};
    check(vmaCreateBuffer(context.allocator, &buffer, &memory,
                          &uniformBuffer, &uniformAllocation, &allocationInfo),
          "Cannot create scene uniform buffer");
    uniformMapped = allocationInfo.pMappedData;

    const std::array<VkDescriptorSetLayoutBinding, 3> bindings{{
        {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1,
         VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        // Portability devices can require an immutable sampler for depth comparison.
        {2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, &shadow.sampler}
    }};
    VkDescriptorSetLayoutCreateInfo layout{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    layout.bindingCount = static_cast<uint32_t>(bindings.size());
    layout.pBindings = bindings.data();
    check(vkCreateDescriptorSetLayout(context.device, &layout, nullptr, &descriptorSetLayout),
          "Cannot create scene descriptor layout");

    const std::array<VkDescriptorPoolSize, 2> poolSizes{{
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1},
        {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2}
    }};
    VkDescriptorPoolCreateInfo pool{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pool.maxSets = 1;
    pool.poolSizeCount = static_cast<uint32_t>(poolSizes.size());
    pool.pPoolSizes = poolSizes.data();
    check(vkCreateDescriptorPool(context.device, &pool, nullptr, &descriptorPool),
          "Cannot create scene descriptor pool");
    VkDescriptorSetAllocateInfo allocate{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    allocate.descriptorPool = descriptorPool;
    allocate.descriptorSetCount = 1;
    allocate.pSetLayouts = &descriptorSetLayout;
    check(vkAllocateDescriptorSets(context.device, &allocate, &descriptorSet),
          "Cannot allocate scene descriptor set");

    VkDescriptorBufferInfo bufferInfo{uniformBuffer, 0, sizeof(SceneUniforms)};
    VkDescriptorImageInfo imageInfo{textureSampler, textureView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkDescriptorImageInfo shadowInfo{VK_NULL_HANDLE, shadow.view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
    std::array<VkWriteDescriptorSet, 3> writes{};
    for (auto& write : writes) {
        write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstSet = descriptorSet;
        write.descriptorCount = 1;
    }
    writes[0].dstBinding = 0;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
    writes[0].pBufferInfo = &bufferInfo;
    writes[1].dstBinding = 1;
    writes[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    writes[1].pImageInfo = &imageInfo;
    writes[2].dstBinding = 2;
    writes[2].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    writes[2].pImageInfo = &shadowInfo;
    vkUpdateDescriptorSets(context.device, static_cast<uint32_t>(writes.size()), writes.data(), 0, nullptr);
}

VkShaderModule loadShader(const char* path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) throw std::runtime_error(std::string("Cannot open shader: ") + path);
    const auto size = file.tellg();
    if (size <= 0 || size % 4 != 0) throw std::runtime_error("Invalid SPIR-V size");
    std::vector<uint32_t> code(static_cast<size_t>(size) / 4);
    file.seekg(0);
    if (!file.read(reinterpret_cast<char*>(code.data()), size))
        throw std::runtime_error("Cannot read shader");
    VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    info.codeSize = static_cast<size_t>(size);
    info.pCode = code.data();
    VkShaderModule module = VK_NULL_HANDLE;
    check(vkCreateShaderModule(graphics::internal::context.device, &info, nullptr, &module),
          "Cannot create shader module");
    return module;
}

void setViewport(VkCommandBuffer command, VkExtent2D extent) {
    const VkViewport viewport{0, 0, static_cast<float>(extent.width), static_cast<float>(extent.height), 0, 1};
    const VkRect2D scissor{{0, 0}, extent};
    vkCmdSetViewport(command, 0, 1, &viewport);
    vkCmdSetScissor(command, 0, 1, &scissor);
}

void drawScene(VkCommandBuffer command) {
    const VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(command, 0, 1, &vertexBuffer, &offset);
    vkCmdBindIndexBuffer(command, indexBuffer, 0, VK_INDEX_TYPE_UINT32);
    for (uint32_t i = 0; i < objectCount; ++i) {
        const uint32_t dynamicOffset = i * uniformStride;
        vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                pipelineLayout, 0, 1, &descriptorSet, 1, &dynamicOffset);
        const bool floor = i == floorIndex;
        const uint32_t count = floor ? static_cast<uint32_t>(floorIndices.size()) : pyramidIndexCount;
        vkCmdDrawIndexed(command, count, 1, floor ? pyramidIndexCount : 0, 0, 0);
    }
}

void drawShadowMap(VkCommandBuffer command) {
    constexpr VkPipelineStageFlags depthStages =
        VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    const bool firstFrame = shadow.layout == VK_IMAGE_LAYOUT_UNDEFINED;
    VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    barrier.srcAccessMask = firstFrame ? 0 : VK_ACCESS_SHADER_READ_BIT;
    barrier.dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
                            VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    barrier.oldLayout = shadow.layout;
    barrier.newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = shadow.image;
    barrier.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
    vkCmdPipelineBarrier(command, firstFrame ? VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT : VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                         depthStages, 0, 0, nullptr, 0, nullptr, 1, &barrier);

    VkRenderingAttachmentInfo depth{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    depth.imageView = shadow.view;
    depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    depth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depth.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    depth.clearValue.depthStencil = {1, 0};
    VkRenderingInfo rendering{VK_STRUCTURE_TYPE_RENDERING_INFO};
    rendering.renderArea.extent = shadowExtent;
    rendering.layerCount = 1;
    rendering.pDepthAttachment = &depth;
    vkCmdBeginRendering(command, &rendering);
    setViewport(command, shadowExtent);
    vkCmdSetDepthBias(command, constantBias, 0, slopeBias);
    vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_GRAPHICS, shadow.pipeline);
    drawScene(command);
    vkCmdEndRendering(command);

    barrier.srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    barrier.oldLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    vkCmdPipelineBarrier(command, depthStages, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &barrier);
    shadow.layout = barrier.newLayout;
}

glm::mat4 makeLightViewProjection(const glm::vec3& rayDirection) {
    constexpr glm::vec3 center(0, -0.4f, 0);
    const glm::vec3 up = std::abs(rayDirection.y) > 0.98f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0);
    const glm::mat4 view = glm::lookAtRH(center - rayDirection * 20.0f, center, up);
    const float half = shadowWidth * 0.5f;
    glm::mat4 projection = glm::orthoRH_ZO(-half, half, -half, half, 0.1f, 40.0f);
    projection[1][1] *= -1;
    return projection * view;
}

}

bool initialize() {
    const auto device = graphics::internal::context.device;
    VkShaderModule vert = VK_NULL_HANDLE, frag = VK_NULL_HANDLE, shadowVert = VK_NULL_HANDLE;
    try {
        createGeometry();
        createTexture();
        createShadowMap();
        createUniformResources();
        vert = loadShader("shaders/pyramid.vert.spv");
        frag = loadShader("shaders/pyramid.frag.spv");
        shadowVert = loadShader("shaders/shadow.vert.spv");

        VkPipelineLayoutCreateInfo layout{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        layout.setLayoutCount = 1;
        layout.pSetLayouts = &descriptorSetLayout;
        check(vkCreatePipelineLayout(device, &layout, nullptr, &pipelineLayout),
              "Cannot create pipeline layout");

        std::array<VkPipelineShaderStageCreateInfo, 2> stages{};
        stages[0].sType = stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].module = vert;
        stages[0].pName = "main";
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].module = frag;
        stages[1].pName = "main";
        VkVertexInputBindingDescription binding{0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
        std::array<VkVertexInputAttributeDescription, 3> attributes{{
            {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, position)},
            {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, normal)},
            {2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Vertex, uv)}
        }};
        VkPipelineVertexInputStateCreateInfo input{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        input.vertexBindingDescriptionCount = 1;
        input.pVertexBindingDescriptions = &binding;
        input.vertexAttributeDescriptionCount = static_cast<uint32_t>(attributes.size());
        input.pVertexAttributeDescriptions = attributes.data();
        VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        viewport.viewportCount = viewport.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        raster.polygonMode = VK_POLYGON_MODE_FILL;
        raster.cullMode = VK_CULL_MODE_NONE;
        raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        raster.lineWidth = 1;
        VkPipelineMultisampleStateCreateInfo samples{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        samples.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineDepthStencilStateCreateInfo depth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        depth.depthTestEnable = depth.depthWriteEnable = VK_TRUE;
        depth.depthCompareOp = VK_COMPARE_OP_LESS;
        VkPipelineColorBlendAttachmentState color{};
        color.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                               VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
        VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        blend.attachmentCount = 1;
        blend.pAttachments = &color;
        std::array<VkDynamicState, 2> dynamicStates{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        dynamic.dynamicStateCount = static_cast<uint32_t>(dynamicStates.size());
        dynamic.pDynamicStates = dynamicStates.data();
        VkGraphicsPipelineCreateInfo pipeline{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        pipeline.stageCount = static_cast<uint32_t>(stages.size());
        pipeline.pStages = stages.data();
        pipeline.pVertexInputState = &input;
        pipeline.pInputAssemblyState = &assembly;
        pipeline.pViewportState = &viewport;
        pipeline.pRasterizationState = &raster;
        pipeline.pMultisampleState = &samples;
        pipeline.pDepthStencilState = &depth;
        pipeline.pColorBlendState = &blend;
        pipeline.pDynamicState = &dynamic;
        pipeline.layout = pipelineLayout;
        pipeline.renderPass = graphics::internal::context.render_pass;
        check(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &pipeline, nullptr,
                                        &graphicsPipeline), "Cannot create graphics pipeline");

        stages[0].module = shadowVert;
        input.vertexAttributeDescriptionCount = 1;
        raster.depthBiasEnable = VK_TRUE;
        blend.attachmentCount = 0;
        blend.pAttachments = nullptr;
        const std::array<VkDynamicState, 3> shadowStates{
            VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_DEPTH_BIAS
        };
        dynamic.dynamicStateCount = static_cast<uint32_t>(shadowStates.size());
        dynamic.pDynamicStates = shadowStates.data();
        VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
        rendering.depthAttachmentFormat = shadow.format;
        pipeline.pNext = &rendering;
        pipeline.stageCount = 1;
        pipeline.renderPass = VK_NULL_HANDLE;
        check(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &pipeline, nullptr,
                                        &shadow.pipeline), "Cannot create dynamic shadow pipeline");
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        vkDestroyShaderModule(device, vert, nullptr);
        vkDestroyShaderModule(device, frag, nullptr);
        vkDestroyShaderModule(device, shadowVert, nullptr);
        shutdown();
        return false;
    }
    vkDestroyShaderModule(device, vert, nullptr);
    vkDestroyShaderModule(device, frag, nullptr);
    vkDestroyShaderModule(device, shadowVert, nullptr);
    return true;
}

void shutdown() {
    const auto& context = graphics::internal::context;
    vkDeviceWaitIdle(context.device);
    vkDestroyPipeline(context.device, graphicsPipeline, nullptr);
    vkDestroyPipeline(context.device, shadow.pipeline, nullptr);
    vkDestroyPipelineLayout(context.device, pipelineLayout, nullptr);
    vkDestroyDescriptorPool(context.device, descriptorPool, nullptr);
    vkDestroyDescriptorSetLayout(context.device, descriptorSetLayout, nullptr);
    vkDestroySampler(context.device, shadow.sampler, nullptr);
    vkDestroyImageView(context.device, shadow.view, nullptr);
    if (shadow.image) vmaDestroyImage(context.allocator, shadow.image, shadow.allocation);
    vkDestroySampler(context.device, textureSampler, nullptr);
    vkDestroyImageView(context.device, textureView, nullptr);
    if (textureImage) vmaDestroyImage(context.allocator, textureImage, textureAllocation);
    if (uniformBuffer) vmaDestroyBuffer(context.allocator, uniformBuffer, uniformAllocation);
    if (indexBuffer) vmaDestroyBuffer(context.allocator, indexBuffer, indexAllocation);
    if (vertexBuffer) vmaDestroyBuffer(context.allocator, vertexBuffer, vertexAllocation);
    graphicsPipeline = VK_NULL_HANDLE;
    pipelineLayout = VK_NULL_HANDLE;
    descriptorPool = VK_NULL_HANDLE;
    descriptorSetLayout = VK_NULL_HANDLE;
    descriptorSet = VK_NULL_HANDLE;
    uniformBuffer = VK_NULL_HANDLE;
    uniformMapped = nullptr;
    uniformStride = 0;
    textureSampler = VK_NULL_HANDLE;
    textureView = VK_NULL_HANDLE;
    textureImage = VK_NULL_HANDLE;
    textureAllocation = VK_NULL_HANDLE;
    indexBuffer = vertexBuffer = VK_NULL_HANDLE;
    shadow = {};
}

void update([[maybe_unused]] double time) {
    const auto& io = ImGui::GetIO();
    const float step = std::min(io.DeltaTime, 0.1f);
    if (!io.WantCaptureKeyboard) {
        if (ImGui::IsKeyDown(ImGuiKey_LeftArrow)) camera.yaw -= 60 * step;
        if (ImGui::IsKeyDown(ImGuiKey_RightArrow)) camera.yaw += 60 * step;
        if (ImGui::IsKeyDown(ImGuiKey_UpArrow)) camera.pitch += 60 * step;
        if (ImGui::IsKeyDown(ImGuiKey_DownArrow)) camera.pitch -= 60 * step;
        camera.pitch = std::clamp(camera.pitch, -89.0f, 89.0f);
        glm::vec3 movement(0);
        if (ImGui::IsKeyDown(ImGuiKey_W)) movement += camera.forward();
        if (ImGui::IsKeyDown(ImGuiKey_S)) movement -= camera.forward();
        if (ImGui::IsKeyDown(ImGuiKey_A)) movement -= camera.right();
        if (ImGui::IsKeyDown(ImGuiKey_D)) movement += camera.right();
        if (ImGui::IsKeyDown(ImGuiKey_Q)) movement.y -= 1;
        if (ImGui::IsKeyDown(ImGuiKey_E)) movement.y += 1;
        if (glm::dot(movement, movement) > 0.0001f)
            camera.position += glm::normalize(movement) * cameraSpeed * step;
        if (ImGui::IsKeyPressed(ImGuiKey_P, false)) camera.perspective = !camera.perspective;
        if (ImGui::IsKeyPressed(ImGuiKey_R, false)) resetScene();
    }
    if (!io.WantCaptureMouse && ImGui::IsMouseDragging(ImGuiMouseButton_Right)) {
        camera.yaw += io.MouseDelta.x * 0.2f;
        camera.pitch = std::clamp(camera.pitch - io.MouseDelta.y * 0.2f, -89.0f, 89.0f);
    }
    camera.yaw = std::remainder(camera.yaw, 360.0f);

    ImGui::SetNextWindowPos(ImVec2(14, 14), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(390, 650), ImGuiCond_FirstUseEver);
    ImGui::Begin("Lab 4: Shadow Mapping");
    ImGui::TextUnformatted("Variant 6: three square pyramids");
    if (ImGui::CollapsingHeader("Shadow mapping", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::SliderFloat("Ortho width", &shadowWidth, 3, 30, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SliderFloat("Constant bias", &constantBias, 0, 16, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SliderFloat("Slope bias", &slopeBias, 0, 8, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    }
    if (ImGui::CollapsingHeader("Camera", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::DragFloat3("Position##camera", &camera.position.x, 0.05f);
        ImGui::SliderFloat("Yaw", &camera.yaw, -180, 180, "%.1f deg");
        ImGui::SliderFloat("Pitch", &camera.pitch, -89, 89, "%.1f deg");
        ImGui::SliderFloat("Roll", &camera.roll, -180, 180, "%.1f deg");
        ImGui::Checkbox("Perspective", &camera.perspective);
        if (camera.perspective)
            ImGui::SliderFloat("Field of view", &camera.fov, 10, 120, "%.1f deg");
        else
            ImGui::SliderFloat("Ortho half-height", &camera.orthoHalfHeight, 0.2f, 15);
        ImGui::DragFloat("Near plane", &camera.nearPlane, 0.01f, 0.01f, 10);
        ImGui::DragFloat("Far plane", &camera.farPlane, 0.5f, 1, 1000);
        camera.nearPlane = std::clamp(camera.nearPlane, 0.01f, 10.0f);
        camera.farPlane = std::clamp(camera.farPlane, camera.nearPlane + 0.1f, 1000.0f);
        ImGui::SliderFloat("Move speed", &cameraSpeed, 0.2f, 10);
        if (ImGui::Button("Reset camera")) camera = initialCamera();
    }
    if (ImGui::CollapsingHeader("Directional light", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::DragFloat3("Ray direction", &lightDirection.x, 0.02f, -1, 1);
        if (glm::dot(lightDirection, lightDirection) < 0.000001f)
            ImGui::TextUnformatted("Zero direction uses (0, -1, 0).");
        ImGui::ColorEdit3("Light color", &lightColor.x);
        ImGui::SliderFloat("Light intensity", &lightIntensity, 0, 5);
    }
    if (ImGui::CollapsingHeader("Ambient light", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::ColorEdit3("Ambient color", &ambientColor.x);
        ImGui::SliderFloat("Intensity##ambient", &ambientIntensity, 0, 1);
    }
    if (ImGui::CollapsingHeader("Material", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::TextUnformatted("Albedo: brick texture (512 x 512)");
        ImGui::ColorEdit3("Specular color", &specularColor.x);
        ImGui::SliderFloat("Shininess", &shininess, 1, 256, "%.1f", ImGuiSliderFlags_Logarithmic);
    }
    if (ImGui::CollapsingHeader("Model transform", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Combo("Model", &selectedModel, "Center pyramid\0Left pyramid\0Right pyramid\0");
        auto& model = models[static_cast<size_t>(selectedModel)];
        ImGui::DragFloat3("Position##model", &model.position.x, 0.02f);
        ImGui::SliderFloat3("Rotation", &model.rotation.x, -180, 180, "%.1f deg");
        ImGui::SliderFloat("Scale", &model.scale, 0.2f, 2);
        if (ImGui::Button("Reset model")) {
            model = initialModels[static_cast<size_t>(selectedModel)];
        }
    }
    if (ImGui::Button("Reset all (R)")) resetScene();
    ImGui::TextWrapped("WASD: move camera | Q/E: down/up\nArrows or right drag: look\nP: projection | R: reset all");
    ImGui::End();
    for (auto& model : models) model.scale = std::clamp(model.scale, 0.2f, 2.0f);
    cameraSpeed = std::clamp(cameraSpeed, 0.2f, 10.0f);
    lightIntensity = std::clamp(lightIntensity, 0.0f, 5.0f);
    ambientIntensity = std::clamp(ambientIntensity, 0.0f, 1.0f);
    shininess = std::clamp(shininess, 1.0f, 256.0f);
}

void render(const graphics::internal::FrameData& fd) {
    const auto& context = graphics::internal::context;
    const auto extent = context.swapchain_extent;
    const float aspect = static_cast<float>(extent.width) / extent.height;
    const glm::mat4 viewProjection = camera.projection(aspect) * camera.view();
    const float directionLengthSquared = glm::dot(lightDirection, lightDirection);
    const glm::vec3 rayDirection = directionLengthSquared >= 0.000001f
        ? glm::normalize(lightDirection) : glm::vec3(0, -1, 0);
    const glm::mat4 lightViewProjection = makeLightViewProjection(rayDirection);
    // prepare() has waited for the previous frame, so the shared mapped UBO is no longer in use.
    for (size_t i = 0; i < objectCount; ++i) {
        const bool floor = i == floorIndex;
        const auto& transform = floor ? floorModel : models[i];
        glm::mat4 model = glm::translate(glm::mat4(1), transform.position);
        model = glm::rotate(model, glm::radians(transform.rotation.y), glm::vec3(0, 1, 0));
        model = glm::rotate(model, glm::radians(transform.rotation.x), glm::vec3(1, 0, 0));
        model = glm::rotate(model, glm::radians(transform.rotation.z), glm::vec3(0, 0, 1));
        model = glm::scale(model, glm::vec3(transform.scale));
        const SceneUniforms uniforms{
            model,
            viewProjection,
            glm::transpose(glm::inverse(model)),
            glm::vec4(camera.position, 1),
            glm::vec4(rayDirection, 0),
            glm::vec4(lightColor, lightIntensity),
            glm::vec4(ambientColor, ambientIntensity),
            glm::vec4(specularColor * (floor ? 0.15f : 1.0f), shininess),
            lightViewProjection,
            floor ? glm::vec4(0.24f, 0.28f, 0.32f, 1) : glm::vec4(0)
        };
        std::memcpy(static_cast<char*>(uniformMapped) + i * uniformStride, &uniforms, sizeof(uniforms));
    }
    check(vmaFlushAllocation(context.allocator, uniformAllocation, 0, VK_WHOLE_SIZE),
          "Cannot flush dynamic scene uniform buffer");

    check(vkResetCommandBuffer(fd.command_buffer, 0), "Cannot reset command buffer");
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    check(vkBeginCommandBuffer(fd.command_buffer, &begin), "Cannot begin command buffer");
    drawShadowMap(fd.command_buffer);

    std::array<VkClearValue, 2> clear{};
    clear[0].color = {{0.06f, 0.08f, 0.12f, 1}};
    clear[1].depthStencil = {1, 0};
    VkRenderPassBeginInfo pass{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
    pass.renderPass = context.render_pass;
    pass.framebuffer = fd.framebuffer;
    pass.renderArea.extent = extent;
    pass.clearValueCount = static_cast<uint32_t>(clear.size());
    pass.pClearValues = clear.data();
    vkCmdBeginRenderPass(fd.command_buffer, &pass, VK_SUBPASS_CONTENTS_INLINE);
    setViewport(fd.command_buffer, extent);
    vkCmdBindPipeline(fd.command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, graphicsPipeline);
    drawScene(fd.command_buffer);
    vkCmdEndRenderPass(fd.command_buffer);
    check(vkEndCommandBuffer(fd.command_buffer), "Cannot end command buffer");
}

}

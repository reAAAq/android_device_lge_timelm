/* SPDX-License-Identifier: Apache-2.0 */
/* Independent GPU draw. No WSI, display server, EGL or gralloc. */
#include "vk-probe.h"
#include "pattern.h"
#include "vert.h"
#include "frag.h"

#define ST(t) .sType = VK_STRUCTURE_TYPE_##t
static const VkFormat format = VK_FORMAT_R8G8B8A8_UNORM;
static const VkImageSubresourceRange color = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
static const VkRect2D rect = {{0, 0}, {SIDE, SIDE}};

static VkDeviceMemory allocate(VkPhysicalDevice gpu, VkDevice dev,
                               VkMemoryRequirements r, VkMemoryPropertyFlags flags)
{
    VkPhysicalDeviceMemoryProperties m;
    vkGetPhysicalDeviceMemoryProperties(gpu, &m);
    for (uint32_t i = 0; i < m.memoryTypeCount; ++i) {
        if (!(r.memoryTypeBits & (1u << i))) continue;
        if ((m.memoryTypes[i].propertyFlags & flags) != flags) continue;
        VkMemoryAllocateInfo ai = {
            ST(MEMORY_ALLOCATE_INFO), .allocationSize = r.size, .memoryTypeIndex = i,
        };
        VkDeviceMemory mem;
        VK_OK(vkAllocateMemory(dev, &ai, NULL, &mem));
        return mem;
    }
    fprintf(stderr, "No memory type for %#x\n", flags);
    exit(1);
}

static VkShaderModule shader(VkDevice dev, const uint32_t *code, size_t size)
{
    VkShaderModuleCreateInfo info = {
        ST(SHADER_MODULE_CREATE_INFO), .codeSize = size, .pCode = code,
    };
    VkShaderModule module;
    VK_OK(vkCreateShaderModule(dev, &info, NULL, &module));
    return module;
}

static VkPipeline pipeline(VkDevice dev, VkPipelineLayout layout)
{
    VkPipelineShaderStageCreateInfo stages[] = {
        {ST(PIPELINE_SHADER_STAGE_CREATE_INFO), .stage = VK_SHADER_STAGE_VERTEX_BIT,
         .module = shader(dev, vert, sizeof(vert)), .pName = "main"},
        {ST(PIPELINE_SHADER_STAGE_CREATE_INFO), .stage = VK_SHADER_STAGE_FRAGMENT_BIT,
         .module = shader(dev, frag, sizeof(frag)), .pName = "main"},
    };
    VkPipelineVertexInputStateCreateInfo input = {ST(PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO)};
    VkPipelineInputAssemblyStateCreateInfo assembly = {
        ST(PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO), .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
    };
    VkViewport viewport = {0, 0, SIDE, SIDE, 0, 1};
    VkPipelineViewportStateCreateInfo vp = {
        ST(PIPELINE_VIEWPORT_STATE_CREATE_INFO), .viewportCount = 1, .pViewports = &viewport,
        .scissorCount = 1, .pScissors = &rect,
    };
    VkPipelineRasterizationStateCreateInfo raster = {
        ST(PIPELINE_RASTERIZATION_STATE_CREATE_INFO), .lineWidth = 1.0f,
    };
    VkPipelineMultisampleStateCreateInfo ms = {
        ST(PIPELINE_MULTISAMPLE_STATE_CREATE_INFO), .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT,
    };
    VkPipelineColorBlendAttachmentState mask = {.colorWriteMask = 0xf};
    VkPipelineColorBlendStateCreateInfo blend = {
        ST(PIPELINE_COLOR_BLEND_STATE_CREATE_INFO), .attachmentCount = 1, .pAttachments = &mask,
    };
    VkPipelineRenderingCreateInfo rendering = {
        ST(PIPELINE_RENDERING_CREATE_INFO), .colorAttachmentCount = 1, .pColorAttachmentFormats = &format,
    };
    VkGraphicsPipelineCreateInfo pi = {
        ST(GRAPHICS_PIPELINE_CREATE_INFO), .pNext = &rendering, .stageCount = 2, .pStages = stages,
        .pVertexInputState = &input, .pInputAssemblyState = &assembly, .pViewportState = &vp,
        .pRasterizationState = &raster, .pMultisampleState = &ms, .pColorBlendState = &blend,
        .layout = layout,
    };
    VkPipeline pipe;
    VK_OK(vkCreateGraphicsPipelines(dev, VK_NULL_HANDLE, 1, &pi, NULL, &pipe));
    for (int i = 0; i < 2; ++i) vkDestroyShaderModule(dev, stages[i].module, NULL);
    return pipe;
}

static void draw(VkCommandBuffer cb, VkPipeline pipe, VkImage image,
                 VkImageView view, VkBuffer readback)
{
    VkCommandBufferBeginInfo begin = {ST(COMMAND_BUFFER_BEGIN_INFO)};
    VK_OK(vkBeginCommandBuffer(cb, &begin));
    VkImageMemoryBarrier bar = {
        ST(IMAGE_MEMORY_BARRIER), .dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
        .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED, .newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image = image, .subresourceRange = color,
    };
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                         0, 0, NULL, 0, NULL, 1, &bar);
    VkRenderingAttachmentInfo target = {
        ST(RENDERING_ATTACHMENT_INFO), .imageView = view, .imageLayout = bar.newLayout,
        .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
        .clearValue.color.float32 = {0, 0, 0, 1},
    };
    VkRenderingInfo ri = {
        ST(RENDERING_INFO), .renderArea = rect, .layerCount = 1,
        .colorAttachmentCount = 1, .pColorAttachments = &target,
    };
    vkCmdBeginRendering(cb, &ri);
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
    vkCmdDraw(cb, 3, 1, 0, 0);
    vkCmdEndRendering(cb);

    bar.oldLayout = bar.newLayout;
    bar.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    bar.srcAccessMask = bar.dstAccessMask;
    bar.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         0, 0, NULL, 0, NULL, 1, &bar);
    VkBufferImageCopy copy = {
        .imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, .imageExtent = {SIDE, SIDE, 1},
    };
    vkCmdCopyImageToBuffer(cb, image, bar.newLayout, readback, 1, &copy);
    VkMemoryBarrier host = {
        ST(MEMORY_BARRIER), .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
        .dstAccessMask = VK_ACCESS_HOST_READ_BIT,
    };
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT,
                         0, 1, &host, 0, NULL, 0, NULL);
    VK_OK(vkEndCommandBuffer(cb));
}

int main(void)
{
    VkInstance instance;
    VkPhysicalDevice gpu = probe(&instance);
    uint32_t count = 0, family = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(gpu, &count, NULL);
    VkQueueFamilyProperties *families = calloc(count, sizeof(*families));
    if (!families) return 1;
    vkGetPhysicalDeviceQueueFamilyProperties(gpu, &count, families);
    while (family < count && !(families[family].queueFlags & VK_QUEUE_GRAPHICS_BIT)) ++family;
    free(families);
    if (family == count) { fprintf(stderr, "No graphics queue\n"); return 1; }
    float priority = 1.0f;
    VkDeviceQueueCreateInfo qi = {
        ST(DEVICE_QUEUE_CREATE_INFO), .queueFamilyIndex = family, .queueCount = 1,
        .pQueuePriorities = &priority,
    };
    VkPhysicalDeviceDynamicRenderingFeatures features = {
        ST(PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES), .dynamicRendering = VK_TRUE,
    };
    VkDeviceCreateInfo di = {
        ST(DEVICE_CREATE_INFO), .pNext = &features, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi,
    };
    VkDevice dev;
    VkQueue queue;
    VK_OK(vkCreateDevice(gpu, &di, NULL, &dev));
    vkGetDeviceQueue(dev, family, 0, &queue);
    VkImageCreateInfo ii = {
        ST(IMAGE_CREATE_INFO), .imageType = VK_IMAGE_TYPE_2D, .format = format,
        .extent = {SIDE, SIDE, 1}, .mipLevels = 1, .arrayLayers = 1, .samples = VK_SAMPLE_COUNT_1_BIT,
        .usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
    };
    VkImage image;
    VK_OK(vkCreateImage(dev, &ii, NULL, &image));
    VkMemoryRequirements req;
    vkGetImageMemoryRequirements(dev, image, &req);
    VkDeviceMemory pixels = allocate(gpu, dev, req, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VK_OK(vkBindImageMemory(dev, image, pixels, 0));
    VkImageViewCreateInfo vi = {
        ST(IMAGE_VIEW_CREATE_INFO), .image = image, .viewType = VK_IMAGE_VIEW_TYPE_2D,
        .format = format, .subresourceRange = color,
    };
    VkImageView view;
    VK_OK(vkCreateImageView(dev, &vi, NULL, &view));
    VkBufferCreateInfo bi = {
        ST(BUFFER_CREATE_INFO), .size = FRAME, .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT,
    };
    VkBuffer readback;
    VK_OK(vkCreateBuffer(dev, &bi, NULL, &readback));
    vkGetBufferMemoryRequirements(dev, readback, &req);
    VkDeviceMemory staging = allocate(gpu, dev, req, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT);
    VK_OK(vkBindBufferMemory(dev, readback, staging, 0));
    VkPipelineLayoutCreateInfo li = {ST(PIPELINE_LAYOUT_CREATE_INFO)};
    VkPipelineLayout layout;
    VK_OK(vkCreatePipelineLayout(dev, &li, NULL, &layout));
    VkPipeline pipe = pipeline(dev, layout);
    VkCommandPoolCreateInfo poolinfo = {ST(COMMAND_POOL_CREATE_INFO), .queueFamilyIndex = family};
    VkCommandPool pool;
    VK_OK(vkCreateCommandPool(dev, &poolinfo, NULL, &pool));
    VkCommandBufferAllocateInfo ai = {
        ST(COMMAND_BUFFER_ALLOCATE_INFO), .commandPool = pool, .commandBufferCount = 1,
    };
    VkCommandBuffer cb;
    VK_OK(vkAllocateCommandBuffers(dev, &ai, &cb));
    draw(cb, pipe, image, view, readback);

    VkFenceCreateInfo fi = {ST(FENCE_CREATE_INFO)};
    VkFence fence;
    VK_OK(vkCreateFence(dev, &fi, NULL, &fence));
    VkSubmitInfo submit = {
        ST(SUBMIT_INFO), .commandBufferCount = 1, .pCommandBuffers = &cb,
    };
    VK_OK(vkQueueSubmit(queue, 1, &submit, fence));
    VK_OK(vkWaitForFences(dev, 1, &fence, VK_TRUE, 5000000000ULL));
    void *data;
    VK_OK(vkMapMemory(dev, staging, 0, VK_WHOLE_SIZE, 0, &data));
    VkMappedMemoryRange range = {ST(MAPPED_MEMORY_RANGE), .memory = staging, .size = VK_WHOLE_SIZE};
    VK_OK(vkInvalidateMappedMemoryRanges(dev, 1, &range));
    int result = verify_pixels("Vulkan", data);
    vkUnmapMemory(dev, staging);
    vkDestroyFence(dev, fence, NULL);
    vkDestroyCommandPool(dev, pool, NULL);
    vkDestroyPipeline(dev, pipe, NULL);
    vkDestroyPipelineLayout(dev, layout, NULL);
    vkDestroyBuffer(dev, readback, NULL);
    vkFreeMemory(dev, staging, NULL);
    vkDestroyImageView(dev, view, NULL);
    vkDestroyImage(dev, image, NULL);
    vkFreeMemory(dev, pixels, NULL);
    vkDestroyDevice(dev, NULL);
    vkDestroyInstance(instance, NULL);
    if (!result) puts("PASS E10.2 Vulkan draw, fence and readback");
    return result;
}

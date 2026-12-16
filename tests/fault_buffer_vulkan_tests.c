/* Runs the production GPU page-fault collector with empty, full and overflowing
 * lists. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vulkan/vulkan.h>

#define VK_OK(call)                                                                                \
    do {                                                                                           \
        VkResult r = (call);                                                                       \
        if (r != VK_SUCCESS) {                                                                     \
            fprintf(stderr, "%s = %d at %d\n", #call, r, __LINE__);                                \
            exit(2);                                                                               \
        }                                                                                          \
    } while (0)
#define REQUIRE(c)                                                                                 \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "FAILED %s at %d\n", #c, __LINE__);                                    \
            exit(1);                                                                               \
        }                                                                                          \
    } while (0)
typedef struct {
    VkBuffer buffer;
    VkDeviceMemory memory;
    uint32_t *mapped;
} Buffer;
static VkDevice device;
static VkPhysicalDevice gpu;

static Buffer make_buffer(VkDeviceSize bytes) {
    Buffer b = {0};
    VkBufferCreateInfo ci = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
                             .size = bytes,
                             .usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT};
    VK_OK(vkCreateBuffer(device, &ci, 0, &b.buffer));
    VkMemoryRequirements req;
    vkGetBufferMemoryRequirements(device, b.buffer, &req);
    VkPhysicalDeviceMemoryProperties props;
    vkGetPhysicalDeviceMemoryProperties(gpu, &props);
    uint32_t type = UINT32_MAX;
    for (uint32_t i = 0; i < props.memoryTypeCount; ++i) {
        VkMemoryPropertyFlags flags =
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        if ((req.memoryTypeBits & (1u << i)) &&
            (props.memoryTypes[i].propertyFlags & flags) == flags) {
            type = i;
            break;
        }
    }
    REQUIRE(type != UINT32_MAX);
    VkMemoryAllocateInfo ai = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
                               .allocationSize = req.size,
                               .memoryTypeIndex = type};
    VK_OK(vkAllocateMemory(device, &ai, 0, &b.memory));
    VK_OK(vkBindBufferMemory(device, b.buffer, b.memory, 0));
    VK_OK(vkMapMemory(device, b.memory, 0, bytes, 0, (void **)&b.mapped));
    return b;
}

int main(int argc, char **argv) {
    REQUIRE(argc <= 2);
    FILE *f = fopen(argc == 2 ? argv[1] : FAULT_BUFFER_TEST_SPV, "rb");
    REQUIRE(f);
    fseek(f, 0, SEEK_END);
    long bytes = ftell(f);
    REQUIRE(bytes > 0 && bytes % sizeof(uint32_t) == 0);
    rewind(f);
    uint32_t *code = malloc(bytes);
    REQUIRE(code);
    REQUIRE(fread(code, 1, bytes, f) == (size_t)bytes);
    fclose(f);
    VkApplicationInfo app = {.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
                             .apiVersion = VK_API_VERSION_1_2};
    VkInstanceCreateInfo ici = {.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
                                .pApplicationInfo = &app};
    VkInstance instance;
    VK_OK(vkCreateInstance(&ici, 0, &instance));
    uint32_t count = 0;
    VK_OK(vkEnumeratePhysicalDevices(instance, &count, NULL));
    REQUIRE(count > 0);
    VkPhysicalDevice *devices = calloc(count, sizeof(*devices));
    REQUIRE(devices);
    VK_OK(vkEnumeratePhysicalDevices(instance, &count, devices));
    for (uint32_t i = 0; i < count; ++i) {
        VkPhysicalDeviceFeatures supported;
        VkPhysicalDeviceProperties properties;
        vkGetPhysicalDeviceFeatures(devices[i], &supported);
        vkGetPhysicalDeviceProperties(devices[i], &properties);
        if (supported.shaderInt64 && supported.robustBufferAccess) {
            gpu = devices[i];
            if (properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU)
                break;
        }
    }
    free(devices);
    REQUIRE(gpu != VK_NULL_HANDLE);
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(gpu, &props);
    printf("GPU %s\n", props.deviceName);
    uint32_t qcount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(gpu, &qcount, 0);
    VkQueueFamilyProperties *families = calloc(qcount, sizeof(*families));
    vkGetPhysicalDeviceQueueFamilyProperties(gpu, &qcount, families);
    uint32_t family = 0;
    while (family < qcount && !(families[family].queueFlags & VK_QUEUE_COMPUTE_BIT))
        ++family;
    REQUIRE(family < qcount);
    free(families);
    float priority = 1;
    VkDeviceQueueCreateInfo qci = {.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
                                   .queueFamilyIndex = family,
                                   .queueCount = 1,
                                   .pQueuePriorities = &priority};
    VkPhysicalDeviceFeatures features = {.shaderInt64 = VK_TRUE, .robustBufferAccess = VK_TRUE};
    VkDeviceCreateInfo dci = {.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
                              .queueCreateInfoCount = 1,
                              .pQueueCreateInfos = &qci,
                              .pEnabledFeatures = &features};
    VK_OK(vkCreateDevice(gpu, &dci, 0, &device));
    VkQueue queue;
    vkGetDeviceQueue(device, family, 0, &queue);
    VkShaderModuleCreateInfo smci = {
        .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = bytes, .pCode = code};
    VkShaderModule module;
    VK_OK(vkCreateShaderModule(device, &smci, 0, &module));
    free(code);
    VkDescriptorSetLayoutBinding bindings[2] = {
        {.binding = 0,
         .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
         .descriptorCount = 1,
         .stageFlags = VK_SHADER_STAGE_COMPUTE_BIT},
        {.binding = 1,
         .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
         .descriptorCount = 1,
         .stageFlags = VK_SHADER_STAGE_COMPUTE_BIT}};
    VkDescriptorSetLayoutCreateInfo lci = {.sType =
                                               VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
                                           .bindingCount = 2,
                                           .pBindings = bindings};
    VkDescriptorSetLayout layout;
    VK_OK(vkCreateDescriptorSetLayout(device, &lci, 0, &layout));
    VkPipelineLayoutCreateInfo pci = {.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
                                      .setLayoutCount = 1,
                                      .pSetLayouts = &layout};
    VkPipelineLayout pipeline_layout;
    VK_OK(vkCreatePipelineLayout(device, &pci, 0, &pipeline_layout));
    VkComputePipelineCreateInfo cpci = {
        .sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
        .stage = {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                  .stage = VK_SHADER_STAGE_COMPUTE_BIT,
                  .module = module,
                  .pName = "main"},
        .layout = pipeline_layout};
    VkPipeline pipeline;
    VK_OK(vkCreateComputePipelines(device, 0, 1, &cpci, 0, &pipeline));
    VkDescriptorPoolSize ps = {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2};
    VkDescriptorPoolCreateInfo dpci = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
                                       .maxSets = 1,
                                       .poolSizeCount = 1,
                                       .pPoolSizes = &ps};
    VkDescriptorPool pool;
    VK_OK(vkCreateDescriptorPool(device, &dpci, 0, &pool));
    VkDescriptorSetAllocateInfo dsai = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
                                        .descriptorPool = pool,
                                        .descriptorSetCount = 1,
                                        .pSetLayouts = &layout};
    VkDescriptorSet set;
    VK_OK(vkAllocateDescriptorSets(device, &dsai, &set));
    Buffer bitmap = make_buffer(64 * 4), result = make_buffer(1024 * 8 + 64);
    VkDescriptorBufferInfo bi[2] = {{bitmap.buffer, 0, 64 * 4}, {result.buffer, 0, 1024 * 8}};
    VkWriteDescriptorSet writes[2] = {{.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                                       .dstSet = set,
                                       .dstBinding = 0,
                                       .descriptorCount = 1,
                                       .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                                       .pBufferInfo = &bi[0]},
                                      {.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                                       .dstSet = set,
                                       .dstBinding = 1,
                                       .descriptorCount = 1,
                                       .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                                       .pBufferInfo = &bi[1]}};
    vkUpdateDescriptorSets(device, 2, writes, 0, 0);
    VkCommandPoolCreateInfo cpi = {.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
                                   .queueFamilyIndex = family};
    VkCommandPool command_pool;
    VK_OK(vkCreateCommandPool(device, &cpi, 0, &command_pool));
    VkCommandBufferAllocateInfo cbai = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
                                        .commandPool = command_pool,
                                        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
                                        .commandBufferCount = 1};
    VkCommandBuffer cmd;
    VK_OK(vkAllocateCommandBuffers(device, &cbai, &cmd));
    const uint32_t cases[] = {0, 1, 63, 1023, 1024, 1800, 2048};
    for (size_t test = 0; test < sizeof(cases) / sizeof(cases[0]); ++test) {
        uint32_t expected = cases[test], collected = 0;
        uint8_t seen[2048] = {0};
        memset(bitmap.mapped, 0, 64 * 4);
        for (uint32_t p = 0; p < expected; ++p)
            bitmap.mapped[p / 32] |= 1u << (p % 32);
        for (uint32_t pass = 0; pass < 4; ++pass) {
            memset(result.mapped, 0, 1024 * 8);
            memset((uint8_t *)result.mapped + 1024 * 8, 0xa5, 64);
            VK_OK(vkResetCommandPool(device, command_pool, 0));
            VkCommandBufferBeginInfo begin = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
            VK_OK(vkBeginCommandBuffer(cmd, &begin));
            VkMemoryBarrier before = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
                                      .srcAccessMask = VK_ACCESS_HOST_WRITE_BIT,
                                      .dstAccessMask =
                                          VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT};
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_HOST_BIT,
                                 VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &before, 0, 0, 0, 0);
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline_layout, 0, 1,
                                    &set, 0, 0);
            vkCmdDispatch(cmd, 1, 1, 1);
            VkMemoryBarrier after = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
                                     .srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT,
                                     .dstAccessMask = VK_ACCESS_HOST_READ_BIT};
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                                 VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &after, 0, 0, 0, 0);
            VK_OK(vkEndCommandBuffer(cmd));
            VkSubmitInfo submit = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
                                   .commandBufferCount = 1,
                                   .pCommandBuffers = &cmd};
            VK_OK(vkQueueSubmit(queue, 1, &submit, 0));
            VK_OK(vkQueueWaitIdle(queue));
            uint32_t actual = result.mapped[0];
            if (actual > 1023)
                actual = 1023;
            const uint64_t *addresses = (const uint64_t *)result.mapped;
            for (uint32_t i = 1; i <= actual; ++i) {
                uint64_t p = addresses[i] >> 12;
                REQUIRE((addresses[i] & 4095) == 0 && p < expected && !seen[p]);
                seen[p] = 1;
                ++collected;
            }
            uint32_t pending = 0;
            for (uint32_t w = 0; w < 64; ++w)
                pending += __builtin_popcount(bitmap.mapped[w]);
            for (uint32_t i = 0; i < 64; ++i)
                REQUIRE(((uint8_t *)result.mapped)[1024 * 8 + i] == 0xa5);
            printf("pages %u pass %u returned %u pending %u\n", expected, pass, actual, pending);
            REQUIRE(collected + pending == expected);
            if (!pending)
                break;
        }
        REQUIRE(collected == expected);
    }
    vkDestroyCommandPool(device, command_pool, 0);
    vkDestroyDescriptorPool(device, pool, 0);
    vkDestroyPipeline(device, pipeline, 0);
    vkDestroyPipelineLayout(device, pipeline_layout, 0);
    vkDestroyDescriptorSetLayout(device, layout, 0);
    vkDestroyShaderModule(device, module, 0);
    Buffer buffers[] = {bitmap, result};
    for (uint32_t i = 0; i < 2; ++i) {
        vkUnmapMemory(device, buffers[i].memory);
        vkDestroyBuffer(device, buffers[i].buffer, 0);
        vkFreeMemory(device, buffers[i].memory, 0);
    }
    vkDestroyDevice(device, 0);
    vkDestroyInstance(instance, 0);
    puts("Fault buffer GPU tests passed");
    return 0;
}

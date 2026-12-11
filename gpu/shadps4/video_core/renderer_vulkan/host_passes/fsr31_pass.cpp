// SPDX-License-Identifier: GPL-2.0-or-later

#include "video_core/renderer_vulkan/host_passes/fsr31_pass.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <span>
#include <utility>
#include <vector>

#include <FidelityFX/host/backends/vk/ffx_vk.h>
#include <FidelityFX/host/ffx_fsr3upscaler.h>
#include <FidelityFX/host/ffx_opticalflow.h>

#include "aln_settings.h"
#include "video_core/host_shaders/fsr31_alpha_comp.h"
#include "video_core/host_shaders/fsr31_flow_source_comp.h"
#include "video_core/host_shaders/fsr31_inputs_comp.h"
#include "video_core/renderer_vulkan/vk_dlss.h"
#include "video_core/renderer_vulkan/vk_frame_capture.h"
#include "video_core/renderer_vulkan/vk_instance.h"
#include "video_core/renderer_vulkan/vk_shader_util.h"
#include "video_core/texture_cache/image.h"

namespace Vulkan::HostPasses {
namespace {

constexpr auto General = vk::ImageLayout::eGeneral;
constexpr auto ShaderRead = vk::ImageLayout::eShaderReadOnlyOptimal;
constexpr auto TransferSource = vk::ImageLayout::eTransferSrcOptimal;
constexpr auto Compute = vk::PipelineStageFlagBits2::eComputeShader;
constexpr vk::ImageSubresourceRange ColorRange{vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1};
constexpr auto ReadWrite = vk::AccessFlagBits2::eShaderRead | vk::AccessFlagBits2::eShaderWrite;

struct InputParameters {
    u32 inverted_depth;
    u32 reset;
    std::array<float, 2> jitter_delta;
};

struct Texture {
    VideoCore::UniqueImage image;
    vk::UniqueImageView view;
    FfxResource resource{};

    DlssImage NgxImage() const {
        return {vk::Image(image), *view, static_cast<VkFormat>(image.image_ci.format),
                {image.image_ci.extent.width, image.image_ci.extent.height}};
    }

    void Create(const Instance& instance, vk::Extent2D extent, vk::Format format) {
        image = VideoCore::UniqueImage(instance.GetDevice(), instance.GetAllocator());
        image.Create({
            .imageType = vk::ImageType::e2D,
            .format = format,
            .extent = {extent.width, extent.height, 1},
            .mipLevels = 1,
            .arrayLayers = 1,
            .samples = vk::SampleCountFlagBits::e1,
            .tiling = vk::ImageTiling::eOptimal,
            .usage = vk::ImageUsageFlagBits::eStorage | vk::ImageUsageFlagBits::eSampled |
                     vk::ImageUsageFlagBits::eTransferSrc | vk::ImageUsageFlagBits::eTransferDst,
        });
        view = Check(instance.GetDevice().createImageViewUnique({
            .image = image,
            .viewType = vk::ImageViewType::e2D,
            .format = format,
            .subresourceRange = ColorRange,
        }));
        const auto handle = static_cast<VkImage>(vk::Image(image));
        resource = ffxGetResourceVK(
            reinterpret_cast<void*>(handle),
            ffxGetImageResourceDescriptionVK(handle, VkImageCreateInfo(image.image_ci)),
            L"Tearaway FSR", FFX_RESOURCE_STATE_UNORDERED_ACCESS);
    }

    void Create(const Instance& instance, const FfxCreateResourceDescription& input,
                vk::Format format) {
        Create(instance, vk::Extent2D{input.resourceDescription.width, input.resourceDescription.height},
               format);
    }
};

struct ComputePass {
    vk::UniqueDescriptorSetLayout descriptors;
    vk::UniquePipelineLayout layout;
    vk::UniquePipeline pipeline;
    u32 sampled_count{};

    void Create(vk::Device device, std::span<const u32> code, u32 sampled, u32 storage) {
        sampled_count = sampled;
        const u32 count = sampled + storage;
        std::array<vk::DescriptorSetLayoutBinding, 6> bindings{};
        for (u32 i = 0; i < count; ++i) {
            bindings[i] = {i, i < sampled ? vk::DescriptorType::eCombinedImageSampler
                                           : vk::DescriptorType::eStorageImage,
                           1, vk::ShaderStageFlagBits::eCompute};
        }
        descriptors = Check(device.createDescriptorSetLayoutUnique({
            .flags = vk::DescriptorSetLayoutCreateFlagBits::ePushDescriptor,
            .bindingCount = count,
            .pBindings = bindings.data(),
        }));
        const vk::PushConstantRange constants{vk::ShaderStageFlagBits::eCompute, 0, sizeof(InputParameters)};
        layout = Check(device.createPipelineLayoutUnique({
            .setLayoutCount = 1,
            .pSetLayouts = &*descriptors,
            .pushConstantRangeCount = 1,
            .pPushConstantRanges = &constants,
        }));
        const vk::UniqueShaderModule shader{CompileSPV(code, device), device};
        pipeline = Check(device.createComputePipelineUnique({}, {
            .stage = {.stage = vk::ShaderStageFlagBits::eCompute, .module = *shader, .pName = "main"},
            .layout = *layout,
        }));
    }

    template <typename Parameters>
    void Run(vk::CommandBuffer cmdbuf, vk::Extent2D extent,
             std::span<const vk::DescriptorImageInfo> images, const Parameters& constants) const {
        static_assert(sizeof(Parameters) <= sizeof(InputParameters));
        std::array<vk::WriteDescriptorSet, 6> writes{};
        for (u32 i = 0; i < images.size(); ++i) {
            writes[i] = {
                .dstBinding = i,
                .descriptorCount = 1,
                .descriptorType = i < sampled_count ? vk::DescriptorType::eCombinedImageSampler
                                                    : vk::DescriptorType::eStorageImage,
                .pImageInfo = &images[i],
            };
        }
        cmdbuf.bindPipeline(vk::PipelineBindPoint::eCompute, *pipeline);
        cmdbuf.pushDescriptorSetKHR(vk::PipelineBindPoint::eCompute, *layout, 0,
                                    std::span{writes.data(), images.size()});
        cmdbuf.pushConstants(*layout, vk::ShaderStageFlagBits::eCompute, 0, sizeof(constants), &constants);
        cmdbuf.dispatch((extent.width + 7) / 8, (extent.height + 7) / 8, 1);
    }
};

void Transition(vk::CommandBuffer cmd, vk::Image image, vk::ImageLayout old_layout,
                vk::ImageLayout new_layout, vk::PipelineStageFlags2 dst_stage,
                vk::AccessFlags2 dst_access) {
    const vk::ImageMemoryBarrier2 barrier{
        .srcStageMask = vk::PipelineStageFlagBits2::eAllCommands,
        .srcAccessMask = vk::AccessFlagBits2::eMemoryRead | vk::AccessFlagBits2::eMemoryWrite,
        .dstStageMask = dst_stage,
        .dstAccessMask = dst_access,
        .oldLayout = old_layout,
        .newLayout = new_layout,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image = image,
        .subresourceRange = ColorRange,
    };
    cmd.pipelineBarrier2({.imageMemoryBarrierCount = 1, .pImageMemoryBarriers = &barrier});
}

void ComputeBarrier(vk::CommandBuffer cmd) {
    const vk::MemoryBarrier2 barrier{
        .srcStageMask = Compute,
        .srcAccessMask = ReadWrite,
        .dstStageMask = Compute,
        .dstAccessMask = ReadWrite,
    };
    cmd.pipelineBarrier2({.memoryBarrierCount = 1, .pMemoryBarriers = &barrier});
}

bool CheckFfx(FfxErrorCode status, const char* operation) {
    if (status == FFX_OK) {
        return true;
    }
    std::printf("FSR 3.1: %s failed (%#x)\n", operation, static_cast<unsigned>(status));
    return false;
}

} // namespace

struct Fsr31Pass::Context {
    vk::Extent2D render;
    vk::Extent2D output;
    bool inverted_depth{};
    bool request_dlss{};
    bool fsr_dispatched{};
    bool has_upscaler{};
    bool has_flow{};
    bool ready{};
    bool images_initialized{};
    bool frame_started{};
    bool finished{};
    u64 scene_id{};
    int32_t frame_index{};
    std::array<float, 2> jitter{};
    std::array<float, 2> previous_jitter{};
    std::chrono::steady_clock::time_point previous_frame{};
    Dlss* dlss{};

    VkDeviceContext vk_context{};
    std::vector<std::byte> scratch;
    FfxFsr3UpscalerContext upscaler{};
    FfxOpticalflowContext flow{};
    Texture depth, motion, mask, flow_source, vectors, scene_change;
    Texture dilated_depth, dilated_motion, previous_depth, result;
    vk::UniqueSampler nearest, linear;
    ComputePass convert_inputs, align_flow_source, copy_alpha;

    ~Context() {
        if (dlss) dlss->ReleaseFeature();
        if (has_flow) ffxOpticalflowContextDestroy(&flow);
        if (has_upscaler) ffxFsr3UpscalerContextDestroy(&upscaler);
    }
};

Fsr31Pass::Fsr31Pass(const Instance& instance, vk::Extent2D render, vk::Extent2D output,
                     bool inverted_depth, bool request_dlss)
    : context{std::make_unique<Context>()} {
    auto& c = *context;
    c.render = render;
    c.output = output;
    c.inverted_depth = inverted_depth;
    c.request_dlss = request_dlss;
    c.dlss = request_dlss ? instance.GetDlss() : nullptr;

    constexpr size_t num_contexts = 2;
    c.vk_context = {
        .vkDevice = instance.GetDevice(),
        .vkPhysicalDevice = instance.GetPhysicalDevice(),
        .vkDeviceProcAddr = VULKAN_HPP_DEFAULT_DISPATCHER.vkGetDeviceProcAddr,
        .shaderFloat16Enabled = instance.IsShaderFloat16Supported(),
        .synchronization2Enabled = VK_TRUE,
    };
    const auto scratch_size = ffxGetScratchMemorySizeVK(c.vk_context.vkPhysicalDevice, num_contexts);
    c.scratch.resize(scratch_size);
    FfxInterface backend{};
    if (!CheckFfx(ffxGetInterfaceVK(&backend, ffxGetDeviceVK(&c.vk_context), c.scratch.data(),
                                   c.scratch.size(), num_contexts), "Vulkan backend")) {
        return;
    }

    const FfxFsr3UpscalerContextDescription upscaler_desc{
        .flags = FFX_FSR3UPSCALER_ENABLE_HIGH_DYNAMIC_RANGE |
                 FFX_FSR3UPSCALER_ENABLE_AUTO_EXPOSURE |
                 FFX_FSR3UPSCALER_ENABLE_MOTION_VECTORS_JITTER_CANCELLATION |
                 (inverted_depth ? FFX_FSR3UPSCALER_ENABLE_DEPTH_INVERTED : 0u),
        .maxRenderSize = {render.width, render.height},
        .maxUpscaleSize = {output.width, output.height},
        .backendInterface = backend,
    };
    c.has_upscaler = CheckFfx(ffxFsr3UpscalerContextCreate(&c.upscaler, &upscaler_desc),
                              "upscaler context");
    if (!c.has_upscaler) {
        return;
    }
    FfxOpticalflowContextDescription flow_desc{
        .backendInterface = backend,
        .resolution = {render.width, render.height},
    };
    c.has_flow = CheckFfx(ffxOpticalflowContextCreate(&c.flow, &flow_desc), "optical flow context");
    if (!c.has_flow) {
        return;
    }

    FfxFsr3UpscalerSharedResourceDescriptions upscale_images{};
    FfxOpticalflowSharedResourceDescriptions flow_images{};
    if (!CheckFfx(ffxFsr3UpscalerGetSharedResourceDescriptions(&c.upscaler, &upscale_images),
                  "upscaler resource descriptions") ||
        !CheckFfx(ffxOpticalflowGetSharedResourceDescriptions(&c.flow, &flow_images),
                  "optical flow resource descriptions")) {
        return;
    }
    c.depth.Create(instance, render, vk::Format::eR32Sfloat);
    c.motion.Create(instance, render, vk::Format::eR16G16Sfloat);
    c.mask.Create(instance, render, vk::Format::eR8Unorm);
    c.flow_source.Create(instance, render, vk::Format::eR16G16B16A16Sfloat);
    c.vectors.Create(instance, flow_images.opticalFlowVector, vk::Format::eR16G16Sint);
    c.scene_change.Create(instance, flow_images.opticalFlowSCD, vk::Format::eR32Uint);
    c.dilated_depth.Create(instance, upscale_images.dilatedDepth, vk::Format::eR32Sfloat);
    c.dilated_motion.Create(instance, upscale_images.dilatedMotionVectors, vk::Format::eR16G16Sfloat);
    c.previous_depth.Create(instance, upscale_images.reconstructedPrevNearestDepth, vk::Format::eR32Uint);
    c.result.Create(instance, output, vk::Format::eR16G16B16A16Sfloat);

    const auto device = instance.GetDevice();
    vk::SamplerCreateInfo sampler{
        .magFilter = vk::Filter::eNearest,
        .minFilter = vk::Filter::eNearest,
        .addressModeU = vk::SamplerAddressMode::eClampToEdge,
        .addressModeV = vk::SamplerAddressMode::eClampToEdge,
        .addressModeW = vk::SamplerAddressMode::eClampToEdge,
    };
    c.nearest = Check(device.createSamplerUnique(sampler));
    sampler.minFilter = sampler.magFilter = vk::Filter::eLinear;
    c.linear = Check(device.createSamplerUnique(sampler));
    c.convert_inputs.Create(device, FSR31_INPUTS_COMP, 3, 3);
    c.align_flow_source.Create(device, FSR31_FLOW_SOURCE_COMP, 1, 1);
    c.copy_alpha.Create(device, FSR31_ALPHA_COMP, 1, 1);
    c.ready = true;
}

Fsr31Pass::~Fsr31Pass() = default;

bool Fsr31Pass::Ready() const {
    return context->ready;
}

bool Fsr31Pass::Matches(vk::Extent2D render, vk::Extent2D output, bool inverted_depth,
                        bool request_dlss) const {
    const auto& c = *context;
    return c.render == render && c.output == output && c.inverted_depth == inverted_depth &&
           c.request_dlss == request_dlss;
}

std::array<float, 2> Fsr31Pass::BeginFrame(u64 scene) {
    auto& c = *context;
    if (!c.ready) {
        return std::array{0.f, 0.f};
    }
    if (c.scene_id != scene) {
        EndHistory();
        c.scene_id = scene;
    }
    if (!c.frame_started || c.finished) {
        c.finished = false;
        c.frame_started = true;
        const int32_t count = ffxFsr3UpscalerGetJitterPhaseCount(c.render.width, c.output.width);
        ffxFsr3UpscalerGetJitterOffset(&c.jitter[0], &c.jitter[1], c.frame_index, count);
        c.frame_index = (c.frame_index + 1) % count;
    }
    return c.jitter;
}

void Fsr31Pass::EndHistory() {
    auto& c = *context;
    c.frame_started = c.finished = false;
    c.previous_frame = {};
    c.frame_index = 0;
}

vk::Image Fsr31Pass::Result() const {
    return context->finished ? vk::Image(context->result.image) : vk::Image{};
}

vk::Image Fsr31Pass::Render(vk::CommandBuffer cmd, vk::Image color, vk::ImageView color_view,
                           vk::ImageView depth_msaa, float sharpness) {
    auto& c = *context;
    if (!c.ready || !c.frame_started || !depth_msaa) {
        return {};
    }
    if (!c.images_initialized) {
        for (auto* image : {&c.depth, &c.motion, &c.mask, &c.flow_source, &c.vectors, &c.scene_change,
                            &c.dilated_depth, &c.dilated_motion, &c.previous_depth, &c.result}) {
            Transition(cmd, image->image, vk::ImageLayout::eUndefined, General, Compute, ReadWrite);
        }
        c.images_initialized = true;
    } else {
        Transition(cmd, c.result.image, TransferSource, General, Compute, ReadWrite);
        Transition(cmd, c.flow_source.image, ShaderRead, General, Compute, ReadWrite);
    }

    const auto now = std::chrono::steady_clock::now();
    const float elapsed = std::chrono::duration<float, std::milli>(now - c.previous_frame).count();
    const bool reset = c.previous_frame == std::chrono::steady_clock::time_point{} || elapsed > 150.f;
    const float frame_ms = reset ? 16.67f : std::clamp(elapsed, 1.f, 100.f);
    c.previous_frame = now;
    const std::array<float, 2> jitter_delta = reset ? std::array<float, 2>{} : std::array{
        c.previous_jitter[0] - c.jitter[0], c.previous_jitter[1] - c.jitter[1]};
    c.previous_jitter = c.jitter;
    const auto color_resource = ffxGetResourceVK(
        reinterpret_cast<void*>(static_cast<VkImage>(color)),
        {FFX_RESOURCE_TYPE_TEXTURE2D, FFX_SURFACE_FORMAT_R16G16B16A16_FLOAT,
         c.render.width, c.render.height, 1, 1, FFX_RESOURCE_FLAGS_NONE, FFX_RESOURCE_USAGE_READ_ONLY},
        L"Tearaway resolved color", FFX_RESOURCE_STATE_COMPUTE_READ);
    const std::array<vk::DescriptorImageInfo, 2> flow_source{{
        {*c.linear, color_view, ShaderRead},
        {{}, *c.flow_source.view, General},
    }};
    c.align_flow_source.Run(cmd, c.render, flow_source, c.jitter);
    Transition(cmd, c.flow_source.image, General, ShaderRead, Compute,
               vk::AccessFlagBits2::eShaderSampledRead);
    auto aligned_color = c.flow_source.resource;
    aligned_color.state = FFX_RESOURCE_STATE_COMPUTE_READ;
    const FfxOpticalflowDispatchDescription flow_desc{
        .commandList = ffxGetCommandListVK(cmd),
        .color = aligned_color,
        .opticalFlowVector = c.vectors.resource,
        .opticalFlowSCD = c.scene_change.resource,
        .reset = reset,
        .backbufferTransferFunction = FFX_BACKBUFFER_TRANSFER_FUNCTION_SCRGB,
        .minMaxLuminance = {0.f, 1000.f},
    };
    if (!CheckFfx(ffxOpticalflowContextDispatch(&c.flow, &flow_desc), "optical flow dispatch")) {
        c.ready = false;
        AlnSettings::Get().active_temporal_upscaler.store(AlnGraphics::Upscaler::Off, std::memory_order_relaxed);
        return {};
    }
    ComputeBarrier(cmd);

    const std::array<vk::DescriptorImageInfo, 6> inputs{{
        {*c.nearest, depth_msaa, vk::ImageLayout::eDepthStencilReadOnlyOptimal},
        {*c.nearest, *c.vectors.view, General},
        {*c.nearest, *c.scene_change.view, General},
        {{}, *c.depth.view, General},
        {{}, *c.motion.view, General},
        {{}, *c.mask.view, General},
    }};
    const InputParameters parameters{c.inverted_depth, reset, jitter_delta};
    c.convert_inputs.Run(cmd, c.render, inputs, parameters);
    ComputeBarrier(cmd);

    bool dlss_applied = false;
    if (c.dlss && c.dlss->Ready()) {
        const DlssFrame frame{
            {color, color_view, VK_FORMAT_R16G16B16A16_SFLOAT, {c.render.width, c.render.height}},
            c.depth.NgxImage(), c.motion.NgxImage(), c.result.NgxImage(),
            c.jitter[0], c.jitter[1], frame_ms, reset,
        };
        for (auto* image : {&c.depth, &c.motion}) {
            Transition(cmd, image->image, General, ShaderRead, Compute,
                       vk::AccessFlagBits2::eShaderSampledRead);
        }
        dlss_applied = c.dlss->Render(cmd, frame, c.inverted_depth);
        for (auto* image : {&c.depth, &c.motion}) {
            Transition(cmd, image->image, ShaderRead, General, Compute, ReadWrite);
        }
    }
    if (!dlss_applied) {
        const FfxFsr3UpscalerDispatchDescription upscale_desc{
            .commandList = ffxGetCommandListVK(cmd),
            .color = color_resource,
            .depth = c.depth.resource,
            .motionVectors = c.motion.resource,
            .reactive = c.mask.resource,
            .dilatedDepth = c.dilated_depth.resource,
            .dilatedMotionVectors = c.dilated_motion.resource,
            .reconstructedPrevNearestDepth = c.previous_depth.resource,
            .output = c.result.resource,
            .jitterOffset = {c.jitter[0], c.jitter[1]},
            .motionVectorScale = {1.f, 1.f},
            .renderSize = {c.render.width, c.render.height},
            .upscaleSize = {c.output.width, c.output.height},
            .enableSharpening = sharpness > 0.f,
            .sharpness = sharpness,
            .frameTimeDelta = frame_ms,
            .preExposure = 1.f,
            .reset = reset || !c.fsr_dispatched,
            // shortcut: the forward renderer has varied camera projections, use representative
            // clip distances for disocclusion until the game camera exports its projection.
            .cameraNear = 0.1f,
            .cameraFar = 1000.f,
            .cameraFovAngleVertical = 1.0f,
            .viewSpaceToMetersFactor = 1.f,
        };
        if (!CheckFfx(ffxFsr3UpscalerContextDispatch(&c.upscaler, &upscale_desc),
                      "upscaler dispatch")) {
            c.ready = false;
            AlnSettings::Get().active_temporal_upscaler.store(AlnGraphics::Upscaler::Off, std::memory_order_relaxed);
            return {};
        }
        if (!c.fsr_dispatched) {
            c.fsr_dispatched = true;
            std::printf("FSR 3.1.4: %ux%u -> %ux%u before DOF and HUD, with optical flow (%s depth)\n",
                        c.render.width, c.render.height, c.output.width, c.output.height,
                        c.inverted_depth ? "inverted" : "forward");
        }
    }
    ComputeBarrier(cmd);
    const std::array<vk::DescriptorImageInfo, 2> alpha{{
        {*c.linear, color_view, ShaderRead},
        {{}, *c.result.view, General},
    }};
    c.copy_alpha.Run(cmd, c.output, alpha, c.jitter);
    Transition(cmd, c.result.image, General, TransferSource, vk::PipelineStageFlagBits2::eCopy,
               vk::AccessFlagBits2::eTransferRead);
    if (FrameCapture::Active()) {
        FrameCapture::Note(dlss_applied ? "\n  DLSS Super Resolution scene reconstruction before HUD\n"
                                       : "\n  FSR 3.1 scene reconstruction before HUD\n");
    }
    AlnSettings::Get().active_temporal_upscaler.store(
        dlss_applied ? c.dlss->Mode() : AlnGraphics::Upscaler::Fsr31, std::memory_order_relaxed);
    c.finished = true;
    return c.result.image;
}

} // namespace Vulkan::HostPasses

// SPDX-License-Identifier: MIT
// NGX lifecycle follows the MSVC bridge in The Last Guardian Definitive
// (IFreemz and tlg contributors).
#include "dlss_bridge.h"

#include <cstdio>
#include <string>

#include <nvsdk_ngx_helpers.h>
#include <nvsdk_ngx_helpers_vk.h>

namespace {

constexpr char ProjectId[] = "16e21e0a-8e08-4c89-92db-00bdbcdef083";
constexpr char EngineVersion[] = "Tearaway Native Vulkan";

struct {
    void (*log)(const char*){};
    std::wstring dll_dir, data_dir;
    const wchar_t* search_path{};
    NVSDK_NGX_FeatureCommonInfo common{};
    NVSDK_NGX_FeatureDiscoveryInfo discovery{};
    VkDevice device{};
    NVSDK_NGX_Parameter* capabilities{};
    NVSDK_NGX_Parameter* params{};
    NVSDK_NGX_Handle* feature{};
    NVSDK_NGX_PerfQuality_Value quality = NVSDK_NGX_PerfQuality_Value_MaxQuality;
} state;

bool Check(const char* operation, NVSDK_NGX_Result status) {
    if (!NVSDK_NGX_FAILED(status)) {
        return true;
    }
    char text[160];
    std::snprintf(text, sizeof(text), "%s failed (NGX %#x)", operation, unsigned(status));
    state.log(text);
    return false;
}

void Configure(const wchar_t* dll_dir, const wchar_t* data_dir, void (*log)(const char*)) {
    state.log = log;
    state.dll_dir = dll_dir;
    state.data_dir = data_dir;
    state.search_path = state.dll_dir.c_str();
    state.common.PathListInfo = {&state.search_path, 1};
    state.discovery.SDKVersion = NVSDK_NGX_Version_API;
    state.discovery.FeatureID = NVSDK_NGX_Feature_SuperSampling;
    state.discovery.Identifier.IdentifierType = NVSDK_NGX_Application_Identifier_Type_Project_Id;
    state.discovery.Identifier.v.ProjectDesc = {ProjectId, NVSDK_NGX_ENGINE_TYPE_CUSTOM,
                                                 EngineVersion};
    state.discovery.ApplicationDataPath = state.data_dir.c_str();
    state.discovery.FeatureInfo = &state.common;
}

bool InstanceExtensions(uint32_t* count, VkExtensionProperties** extensions) {
    return Check("instance extension query", NVSDK_NGX_VULKAN_GetFeatureInstanceExtensionRequirements(
                                                 &state.discovery, count, extensions));
}

bool DeviceExtensions(VkInstance instance, VkPhysicalDevice physical, uint32_t* count,
                      VkExtensionProperties** extensions) {
    NVSDK_NGX_FeatureRequirement support{};
    if (!Check("feature requirement query", NVSDK_NGX_VULKAN_GetFeatureRequirements(
                                                instance, physical, &state.discovery, &support))) {
        return false;
    }
    if (support.FeatureSupported != NVSDK_NGX_FeatureSupportResult_Supported) {
        state.log("the NVIDIA device or driver does not support Super Resolution");
        return false;
    }
    return Check("device extension query", NVSDK_NGX_VULKAN_GetFeatureDeviceExtensionRequirements(
                                               instance, physical, &state.discovery, count,
                                               extensions));
}

bool Initialize(VkInstance instance, VkPhysicalDevice physical, VkDevice device,
                PFN_vkGetInstanceProcAddr get_instance_proc, PFN_vkGetDeviceProcAddr get_device_proc) {
    if (!Check("initialization", NVSDK_NGX_VULKAN_Init_with_ProjectID(
                                     ProjectId, NVSDK_NGX_ENGINE_TYPE_CUSTOM, EngineVersion,
                                     state.data_dir.c_str(), instance, physical, device,
                                     get_instance_proc, get_device_proc, &state.common))) {
        return false;
    }
    state.device = device;
    if (!Check("capability query", NVSDK_NGX_VULKAN_GetCapabilityParameters(&state.capabilities))) {
        return false;
    }
    int available{};
    NVSDK_NGX_Parameter_GetI(state.capabilities, NVSDK_NGX_Parameter_SuperSampling_Available, &available);
    return available != 0;
}

bool OptimalRenderSize(VkExtent2D output, VkExtent2D* render) {
    VkExtent2D min{}, max{};
    float sharpness{};
    return Check("optimal render size", NGX_DLSS_GET_OPTIMAL_SETTINGS(
        state.capabilities, output.width, output.height, state.quality,
        &render->width, &render->height, &max.width, &max.height, &min.width, &min.height, &sharpness));
}

void ReleaseFeature() {
    if (state.feature) {
        NVSDK_NGX_VULKAN_ReleaseFeature(state.feature);
        state.feature = nullptr;
    }
    if (state.params) {
        NVSDK_NGX_VULKAN_DestroyParameters(state.params);
        state.params = nullptr;
    }
}

bool Create(VkCommandBuffer cmd, VkExtent2D input, VkExtent2D output, int32_t inverted_depth) {
    if (!Check("parameter allocation", NVSDK_NGX_VULKAN_AllocateParameters(&state.params))) {
        return false;
    }
    NVSDK_NGX_DLSS_Create_Params params{};
    params.Feature.InWidth = input.width;
    params.Feature.InHeight = input.height;
    params.Feature.InTargetWidth = output.width;
    params.Feature.InTargetHeight = output.height;
    params.Feature.InPerfQualityValue = state.quality;
    // Flow is measured between the rendered images, including the viewport jitter.
    params.InFeatureCreateFlags = NVSDK_NGX_DLSS_Feature_Flags_MVLowRes |
                                  NVSDK_NGX_DLSS_Feature_Flags_MVJittered |
                                  NVSDK_NGX_DLSS_Feature_Flags_IsHDR |
                                  NVSDK_NGX_DLSS_Feature_Flags_AutoExposure |
                                  (inverted_depth ? NVSDK_NGX_DLSS_Feature_Flags_DepthInverted : 0);
    return Check("Super Resolution creation", NGX_VULKAN_CREATE_DLSS_EXT1(
                                                 state.device, cmd, 1, 1, &state.feature,
                                                 state.params, &params)) && state.feature;
}

NVSDK_NGX_Resource_VK Resource(const DlssImage& image, bool writable = false) {
    constexpr VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    return NVSDK_NGX_Create_ImageView_Resource_VK(image.view, image.image, range, image.format,
                                                  image.extent.width, image.extent.height, writable);
}

bool Evaluate(VkCommandBuffer cmd, const DlssFrame* frame) {
    auto color = Resource(frame->color);
    auto depth = Resource(frame->depth);
    auto motion = Resource(frame->motion);
    auto output = Resource(frame->output, true);
    NVSDK_NGX_VK_DLSS_Eval_Params params{};
    params.Feature.pInColor = &color;
    params.Feature.pInOutput = &output;
    params.pInDepth = &depth;
    params.pInMotionVectors = &motion;
    params.InRenderSubrectDimensions = {frame->color.extent.width, frame->color.extent.height};
    params.InJitterOffsetX = frame->jitter_x;
    params.InJitterOffsetY = frame->jitter_y;
    params.InPreExposure = params.InExposureScale = 1.f;
    params.InMVScaleX = params.InMVScaleY = 1.f;
    params.InFrameTimeDeltaInMsec = frame->frame_ms;
    params.InReset = frame->reset;
    return Check("Super Resolution evaluation",
                 NGX_VULKAN_EVALUATE_DLSS_EXT(cmd, state.feature, state.params, &params));
}

void Shutdown() {
    ReleaseFeature();
    if (state.capabilities) {
        NVSDK_NGX_VULKAN_DestroyParameters(state.capabilities);
        state.capabilities = nullptr;
    }
    if (state.device) {
        NVSDK_NGX_VULKAN_Shutdown1(state.device);
        state.device = {};
    }
}

} // namespace

extern "C" __declspec(dllexport) const DlssBridge* TearawayDlssBridge() {
    static const DlssBridge api{DlssBridgeVersion, Configure, InstanceExtensions, DeviceExtensions,
                                Initialize, OptimalRenderSize, Create, Evaluate, ReleaseFeature, Shutdown};
    return &api;
}

extern "C" __declspec(dllexport) void TearawayDlssSetMode(DlssMode mode) {
    switch (mode) {
    case DlssMode::Quality: state.quality = NVSDK_NGX_PerfQuality_Value_MaxQuality; break;
    case DlssMode::Balanced: state.quality = NVSDK_NGX_PerfQuality_Value_Balanced; break;
    case DlssMode::Performance: state.quality = NVSDK_NGX_PerfQuality_Value_MaxPerf; break;
    case DlssMode::UltraPerformance: state.quality = NVSDK_NGX_PerfQuality_Value_UltraPerformance; break;
    }
}

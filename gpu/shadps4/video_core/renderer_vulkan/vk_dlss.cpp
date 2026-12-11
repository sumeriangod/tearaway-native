// SPDX-License-Identifier: GPL-2.0-or-later

#include "video_core/renderer_vulkan/vk_dlss.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <span>
#include <string_view>

#include "common/path_util.h"

#ifdef _WIN32
#include <windows.h>
#endif

namespace Vulkan {
namespace {

#ifdef _WIN32
void Log(const char* message) {
    std::printf("DLSS: %s\n", message);
}

DlssMode BridgeMode(AlnGraphics::Upscaler mode) {
    using AlnGraphics::Upscaler;
    switch (mode) {
    case Upscaler::DlssBalanced: return DlssMode::Balanced;
    case Upscaler::DlssPerformance: return DlssMode::Performance;
    case Upscaler::DlssUltraPerformance: return DlssMode::UltraPerformance;
    default: return DlssMode::Quality;
    }
}
#endif

bool AppendExtensions(std::span<const VkExtensionProperties> required,
                      std::span<const vk::ExtensionProperties> available,
                      std::vector<const char*>& enabled) {
    for (const auto& extension : required) {
        const std::string_view name = extension.extensionName;
        const bool present = std::ranges::any_of(available, [&](const auto& item) {
            return name == item.extensionName.data() && item.specVersion >= extension.specVersion;
        });
        if (!present) {
            std::printf("DLSS: missing Vulkan extension %s\n", extension.extensionName);
            return false;
        }
    }
    for (const auto& extension : required) {
        if (std::ranges::none_of(enabled, [&](std::string_view name) {
                return name == extension.extensionName;
            })) {
            enabled.push_back(extension.extensionName);
        }
    }
    return true;
}

} // namespace

std::unique_ptr<Dlss> Dlss::Load(AlnGraphics::Upscaler mode) {
    if (!AlnGraphics::IsDlss(mode)) {
        return {};
    }
#ifdef _WIN32
    std::wstring executable(32768, L'\0');
    const DWORD length = GetModuleFileNameW(nullptr, executable.data(), DWORD(executable.size()));
    if (!length || length >= executable.size()) {
        Log("could not find the executable directory; using FSR 3.1");
        return {};
    }
    executable.resize(length);
    const auto directory = std::filesystem::path{executable}.parent_path();
    std::error_code error;
    if (!std::filesystem::is_regular_file(directory / L"nvngx_dlss.dll", error)) {
        Log("nvngx_dlss.dll is missing; using FSR 3.1");
        return {};
    }
    const auto path = directory / L"tearaway_dlss.dll";
    const HMODULE module = LoadLibraryExW(path.c_str(), nullptr,
                                          LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR |
                                          LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    if (!module) {
        Log("tearaway_dlss.dll could not be loaded; using FSR 3.1");
        return {};
    }
    const auto get_api =
        reinterpret_cast<GetDlssBridge>(GetProcAddress(module, "TearawayDlssBridge"));
    const auto* api = get_api ? get_api() : nullptr;
    if (!api || api->version != DlssBridgeVersion) {
        FreeLibrary(module);
        Log("incompatible tearaway_dlss.dll; using FSR 3.1");
        return {};
    }
    const auto set_mode = reinterpret_cast<SetDlssMode>(GetProcAddress(module, "TearawayDlssSetMode"));
    if (set_mode) {
        set_mode(BridgeMode(mode));
    } else if (mode != AlnGraphics::Upscaler::Dlss) {
        FreeLibrary(module);
        Log("the selected mode needs an updated tearaway_dlss.dll; using FSR 3.1");
        return {};
    }
    const auto data = Common::FS::GetUserPath(Common::FS::PathType::CacheDir) / "dlss";
    std::filesystem::create_directories(data, error);
    if (error) {
        FreeLibrary(module);
        Log("could not create the NGX cache directory; using FSR 3.1");
        return {};
    }
    api->configure(directory.c_str(), data.c_str(), Log);
    return std::unique_ptr<Dlss>(new Dlss{module, api, mode});
#else
    std::puts("DLSS: Windows prototype; using FSR 3.1");
    return {};
#endif
}

Dlss::~Dlss() {
    api->shutdown();
#ifdef _WIN32
    FreeLibrary(static_cast<HMODULE>(module));
#endif
}

void Dlss::Fallback(const char* reason) {
    eligible = ready = false;
    std::printf("DLSS: %s; using FSR 3.1\n", reason);
}

void Dlss::AddInstanceExtensions(std::vector<const char*>& enabled) {
    uint32_t count{};
    VkExtensionProperties* required{};
    const auto [result, available] = vk::enumerateInstanceExtensionProperties();
    if (result != vk::Result::eSuccess || !api->instance_extensions(&count, &required) ||
        !AppendExtensions({required, count}, available, enabled)) {
        Fallback("required Vulkan instance extensions are unavailable");
    }
}

void Dlss::AddDeviceExtensions(vk::Instance instance, vk::PhysicalDevice physical,
                               std::vector<const char*>& enabled) {
    if (!eligible) {
        return;
    }
    if (physical.getProperties().vendorID != 0x10de) {
        Fallback("requires an NVIDIA RTX GPU");
        return;
    }
    uint32_t count{};
    VkExtensionProperties* required{};
    const auto [result, available] = physical.enumerateDeviceExtensionProperties();
    if (result != vk::Result::eSuccess ||
        !api->device_extensions(instance, physical, &count, &required) ||
        !AppendExtensions({required, count}, available, enabled)) {
        Fallback("DLSS support or the required Vulkan device extensions are unavailable");
    }
}

void Dlss::Initialize(vk::Instance instance, vk::PhysicalDevice physical, vk::Device device) {
    if (eligible) {
        ready = api->initialize(instance, physical, device,
                                VULKAN_HPP_DEFAULT_DISPATCHER.vkGetInstanceProcAddr,
                                VULKAN_HPP_DEFAULT_DISPATCHER.vkGetDeviceProcAddr);
        if (!ready) {
            Fallback("NGX initialization or capability check failed");
        }
    }
}

vk::Extent2D Dlss::OptimalRenderSize(vk::Extent2D output) {
    if (optimal_output == output) {
        return optimal_render;
    }
    if (!ready) {
        return {};
    }
    VkExtent2D render{};
    if (!api->optimal_render_size(output, &render) || !render.width || !render.height ||
        render.width >= output.width || render.height >= output.height) {
        Fallback("could not select a render size for the requested mode");
        return {};
    }
    optimal_output = output;
    optimal_render = render;
    return optimal_render;
}

bool Dlss::Render(vk::CommandBuffer cmd, const DlssFrame& frame, bool inverted_depth) {
    const bool first = !created;
    if (first) {
        created = api->create(cmd, frame.color.extent, frame.output.extent, inverted_depth);
    }
    if (!created || !api->evaluate(cmd, &frame)) {
        Fallback(created ? "Super Resolution evaluation failed" : "Super Resolution creation failed");
        return false;
    }
    if (first) {
        std::printf("DLSS Super Resolution: %s active %ux%u -> %ux%u before DOF and HUD; "
                    "linear HDR, auto exposure, %s depth, optical-flow motion in render pixels "
                    "(current to previous, jitter included), jitter %.3f %.3f, frame %.2f ms, reset %d\n",
                    AlnGraphics::UpscalerChoiceOf(mode).label, frame.color.extent.width, frame.color.extent.height,
                    frame.output.extent.width, frame.output.extent.height,
                    inverted_depth ? "inverted" : "forward", frame.jitter_x, frame.jitter_y,
                    frame.frame_ms, frame.reset);
    }
    return true;
}

void Dlss::ReleaseFeature() {
    api->release_feature();
    created = false;
}

} // namespace Vulkan

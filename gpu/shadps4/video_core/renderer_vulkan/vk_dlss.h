// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <memory>
#include <vector>

#include "aln_graphics.h"
#include "video_core/renderer_vulkan/vk_common.h"
#include "../../../dlss_bridge/dlss_bridge.h"

namespace Vulkan {

class Dlss {
public:
    static std::unique_ptr<Dlss> Load(AlnGraphics::Upscaler mode);
    ~Dlss();

    void AddInstanceExtensions(std::vector<const char*>& enabled);
    void AddDeviceExtensions(vk::Instance instance, vk::PhysicalDevice physical,
                             std::vector<const char*>& enabled);
    void Initialize(vk::Instance instance, vk::PhysicalDevice physical, vk::Device device);
    bool Ready() const { return ready; }
    AlnGraphics::Upscaler Mode() const { return mode; }
    vk::Extent2D OptimalRenderSize(vk::Extent2D output);
    bool Render(vk::CommandBuffer cmd, const DlssFrame& frame, bool inverted_depth);
    void ReleaseFeature();

private:
    Dlss(void* module, const DlssBridge* api, AlnGraphics::Upscaler mode)
        : module{module}, api{api}, mode{mode} {}
    void Fallback(const char* reason);

    void* module;
    const DlssBridge* api;
    const AlnGraphics::Upscaler mode;
    vk::Extent2D optimal_output{}, optimal_render{};
    bool eligible = true;
    bool ready = false;
    bool created = false;
};

} // namespace Vulkan

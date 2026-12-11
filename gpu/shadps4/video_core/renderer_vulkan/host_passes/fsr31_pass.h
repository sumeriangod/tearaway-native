// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <array>
#include <memory>

#include "common/types.h"
#include "video_core/renderer_vulkan/vk_common.h"

namespace Vulkan {
class Instance;

namespace HostPasses {

class Fsr31Pass {
public:
    Fsr31Pass(const Instance& instance, vk::Extent2D render, vk::Extent2D output,
              bool inverted_depth, bool request_dlss);
    ~Fsr31Pass();

    bool Ready() const;
    bool Matches(vk::Extent2D render, vk::Extent2D output, bool inverted_depth,
                 bool request_dlss) const;
    std::array<float, 2> BeginFrame(u64 scene);
    void EndHistory();
    vk::Image Result() const;
    vk::Image Render(vk::CommandBuffer cmdbuf, vk::Image color, vk::ImageView color_view,
                     vk::ImageView depth_msaa, float sharpness);

private:
    struct Context;
    std::unique_ptr<Context> context;
};

} // namespace HostPasses
} // namespace Vulkan

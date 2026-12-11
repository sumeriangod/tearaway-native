// SPDX-License-Identifier: MIT
#pragma once

#include <stdint.h>
#include <vulkan/vulkan.h>

// POD interface between the CLANG64 renderer and the optional MSVC DLL.
struct DlssImage {
    VkImage image;
    VkImageView view;
    VkFormat format;
    VkExtent2D extent;
};

struct DlssFrame {
    DlssImage color, depth, motion, output;
    float jitter_x, jitter_y;
    float frame_ms;
    int32_t reset;
};

enum class DlssMode : uint32_t { Quality, Balanced, Performance, UltraPerformance };

struct DlssBridge {
    uint32_t version;
    void (*configure)(const wchar_t* dll_dir, const wchar_t* data_dir, void (*log)(const char*));
    bool (*instance_extensions)(uint32_t* count, VkExtensionProperties** extensions);
    bool (*device_extensions)(VkInstance, VkPhysicalDevice, uint32_t* count,
                              VkExtensionProperties** extensions);
    bool (*initialize)(VkInstance, VkPhysicalDevice, VkDevice, PFN_vkGetInstanceProcAddr,
                       PFN_vkGetDeviceProcAddr);
    bool (*optimal_render_size)(VkExtent2D output, VkExtent2D* render);
    bool (*create)(VkCommandBuffer, VkExtent2D input, VkExtent2D output, int32_t inverted_depth);
    bool (*evaluate)(VkCommandBuffer, const DlssFrame*);
    void (*release_feature)();
    void (*shutdown)();
};

inline constexpr uint32_t DlssBridgeVersion = 2;
using GetDlssBridge = const DlssBridge* (*)();
// Optional export. A bridge without it uses Quality for both the size query and feature creation.
using SetDlssMode = void (*)(DlssMode);

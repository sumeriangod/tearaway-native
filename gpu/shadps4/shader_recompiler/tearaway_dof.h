// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/types.h"

namespace Shader {

// Output widths and tile sizes of the 1.00 and 1.04 depth-of-field kernels.
struct TearawayDofPass {
    u32 native_width;
    u32 native_height;
    u32 tile_size;
    u32 flag_word;
    u32 flag;
};

inline TearawayDofPass GetTearawayDofPass(u64 shader_hash) {
    switch (shader_hash) {
    case 0x6dfa44f2:
    case 0x7da3f206: // Builds both low-resolution tile masks.
        return {1920, 1080, 32, 0, 0};
    case 0xd0934ca6:
    case 0x9238fc46:
    case 0x18de910a:
    case 0x8becc6e7:
        return {960, 540, 8, 61, 0x00400000};
    case 0x13f574de:
    case 0x9884105c:
        return {480, 270, 8, 293, 0x00800000};
    case 0xd618c16e:
    case 0xd50406c6:
        return {480, 270, 8, 597, 0x00800000};
    default:
        return {};
    }
}

} // namespace Shader

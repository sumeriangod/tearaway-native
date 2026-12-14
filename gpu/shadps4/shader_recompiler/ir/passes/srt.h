// SPDX-FileCopyrightText: Copyright 2024 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <vector>
#include <boost/container/set.hpp>
#include <boost/container/small_vector.hpp>
#include "common/types.h"

namespace Serialization {
struct Archive;
}

namespace Shader {

// Each Tearaway surface layer carries three texture descriptors following ten constants.
// The original SRT walker captures the first iteration only. Keep the remaining records
// in the draw snapshot so the Vulkan thread never has to follow a live guest pointer.
struct MaterialLayers {
    static constexpr u32 Limit = 20;
    static constexpr u32 Stride = 34;
    static constexpr u32 FirstImage = 10;
    static constexpr u32 Images = 3;
    static constexpr u32 ExtraBindings = Images * (Limit - 1);
    u16 count{};
    u16 pointer{};

    void Snapshot(std::vector<u32>& flat) const;
};

using PFN_SrtWalker = void PS4_SYSV_ABI (*)(const u32* /*user_data*/, u32* /*flat_dst*/);
PFN_SrtWalker RegisterWalkerCode(const u8* ptr, size_t size);
[[nodiscard]] bool WalkSrt(PFN_SrtWalker walker, const u32* user_data, size_t words,
                           std::vector<u32>& flat, u64 shader_hash, const MaterialLayers& layers = {});

// Abort translation before patching resources from a partial table. Retry on a later draw.
struct SrtReadFault {};

struct PersistentSrtInfo {
    // Special case when fetch shader uses step rates.
    struct SrtSharpReservation {
        u32 sgpr_base;
        u32 dword_offset;
        u32 num_dwords;
    };

    PFN_SrtWalker walker_func{};
    size_t walker_func_size{};
    u32 flattened_bufsize_dw = 16; // NumUserDataRegs

    void Serialize(Serialization::Archive& ar) const;
    bool Deserialize(Serialization::Archive& ar);
};

} // namespace Shader

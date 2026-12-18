// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <algorithm>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <vector>

#include "common/types.h"
#include "shader_recompiler/runtime_info.h"

namespace Shader {
struct Info;
struct Pools;
struct Profile;
struct StageSpecialization;
namespace Backend {
struct Bindings;
}
} // namespace Shader

namespace Vulkan::ShaderRecipes {

class ImageMappings {
public:
    struct Range {
        VAddr address;
        u64 size;

        bool operator==(const Range&) const = default;
    };
    enum class Mode { Disabled, Record, Replay };

    explicit ImageMappings(Mode mode, std::vector<Range> ranges = {});
    ~ImageMappings();
    ImageMappings(const ImageMappings&) = delete;
    ImageMappings& operator=(const ImageMappings&) = delete;

    bool Contains(VAddr address, u64 size);
    std::span<const Range> Ranges() const {
        return ranges;
    }

    static thread_local ImageMappings* active;

private:
    ImageMappings* const previous;
    const Mode mode;
    std::vector<Range> ranges;
};

bool Recording();
void Record(const Shader::Info& info, const Shader::RuntimeInfo& runtime,
            const Shader::Backend::Bindings& bindings, std::span<const u32> code, u32 permutation,
            std::span<const ImageMappings::Range> image_mappings);
void RecordSlot(u64 key, const Shader::StageSpecialization& spec);

using StageSlots = std::unordered_map<u64, u64>;

// Only used during native-clip preparation. The draw-time specialization
// comparison tolerates unbound resources, so it cannot prove equivalence here.
class NativeFragments {
public:
    void Add(u64 program, u32 permutation, u64 slot, const std::vector<u8>& specialization,
             const std::vector<u32>& spirv, bool adapted) {
        if (specialization.empty() || spirv.empty()) {
            return;
        }
        auto& group = groups[{program, specialization, spirv}];
        group.adapted |= adapted;
        group.slots.emplace_back(permutation, slot);
    }

    StageSlots Equivalents() const {
        StageSlots result;
        for (const auto& [key, group] : groups) {
            if (!group.adapted || group.slots.size() < 2) {
                continue;
            }
            // FindPermutation normally returns the lowest matching slot.
            const auto first = std::ranges::min_element(group.slots)->second;
            for (const auto& [index, slot] : group.slots) {
                result.emplace(slot, first);
            }
        }
        return result;
    }

private:
    struct Group {
        bool adapted{};
        std::vector<std::pair<u32, u64>> slots;
    };
    std::map<std::tuple<u64, std::vector<u8>, std::vector<u32>>, Group> groups;
};

struct Catalog {
    u64 digest{};
    size_t elf_offset_delta{};
    std::vector<std::string> sources;
    std::vector<std::vector<u8>> shaders;
    std::vector<std::vector<u8>> pipelines;
    StageSlots native_fragments;
};

// Catalogs recorded with NVIDIA's workaround can contain an extra fragment input.
// The translation state is always captured before injection. The first lookup key
// of a program is captured afterwards, and subsequent keys before it.
inline bool AdaptFragmentClipDistance(Shader::RuntimeInfo& runtime, Shader::RuntimeInfo& lookup,
                                      bool needs_emulation) {
    if (needs_emulation || runtime.hw_stage != Shader::HwStage::Fragment ||
        !runtime.hw.fs.clip_distance_emulation) {
        return false;
    }
    runtime.hw.fs.clip_distance_emulation = false;
    lookup.hw.fs.clip_distance_emulation = false;
    lookup.hw.fs.num_inputs = runtime.hw.fs.num_inputs;
    return true;
}

void SetGameDirectory(const char* root);
std::optional<Catalog> ReadEmbeddedCatalog(std::string_view version);
std::optional<Catalog> LoadCatalog(std::string_view version);
StageSlots MaterializeShaders(Catalog& catalog, Shader::Pools& pools, const Shader::Profile& profile,
                              bool merge, const std::function<void()>& progress);

} // namespace Vulkan::ShaderRecipes

// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "common/types.h"

namespace Shader {
struct Info;
struct Pools;
struct Profile;
struct RuntimeInfo;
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

struct Catalog {
    u64 digest{};
    size_t elf_offset_delta{};
    std::vector<std::string> sources;
    std::vector<std::vector<u8>> shaders;
    std::vector<std::vector<u8>> pipelines;
};

using StageSlots = std::unordered_map<u64, u64>;

void SetGameDirectory(const char* root);
std::optional<Catalog> LoadCatalog(std::string_view version);
StageSlots MaterializeShaders(Catalog& catalog, Shader::Pools& pools, const Shader::Profile& profile,
                              bool merge, const std::function<void()>& progress);

} // namespace Vulkan::ShaderRecipes

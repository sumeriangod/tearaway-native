// SPDX-License-Identifier: GPL-2.0-or-later

#include "video_core/renderer_vulkan/vk_shader_recipes.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <unordered_map>
#include <unordered_set>

#include <miniz.h>
#include <xxhash.h>

#include "common/hash.h"
#include "common/io_file.h"
#include "common/logging/log.h"
#include "common/path_util.h"
#include "common/serdes.h"
#include "shader_recompiler/backend/spirv/emit_spirv.h"
#include "shader_recompiler/frontend/fetch_shader.h"
#include "shader_recompiler/recompiler.h"
#include "shader_recompiler/specialization.h"
#include "video_core/renderer_vulkan/vk_pipeline_serialization.h"

extern "C" int runtime_memory_is_mapped(uintptr_t address, uint64_t size);

#ifdef _WIN32
asm(".section .rdata,\"dr\"\n"
#else
asm(".section .rodata\n"
    ".hidden tearaway_shader_catalog_100\n"
    ".hidden tearaway_shader_catalog_100_end\n"
    ".hidden tearaway_shader_catalog_104\n"
    ".hidden tearaway_shader_catalog_104_end\n"
#endif
    ".global tearaway_shader_catalog_100\n"
    "tearaway_shader_catalog_100:\n"
    ".incbin \"" TEARAWAY_SHADER_CATALOG_100 "\"\n"
    ".global tearaway_shader_catalog_100_end\n"
    "tearaway_shader_catalog_100_end:\n"
    ".global tearaway_shader_catalog_104\n"
    "tearaway_shader_catalog_104:\n"
    ".incbin \"" TEARAWAY_SHADER_CATALOG_104 "\"\n"
    ".global tearaway_shader_catalog_104_end\n"
    "tearaway_shader_catalog_104_end:\n"
    ".text\n");
extern "C" const u8 tearaway_shader_catalog_100[];
extern "C" const u8 tearaway_shader_catalog_100_end[];
extern "C" const u8 tearaway_shader_catalog_104[];
extern "C" const u8 tearaway_shader_catalog_104_end[];

namespace Vulkan::ShaderRecipes {
namespace {

constexpr u32 RecipeVersion = 3;
constexpr u32 CatalogVersion = 4;
constexpr size_t CodePrefixSize = 16;
constexpr u32 MaxCatalogSize = 16u * 1024 * 1024;
constexpr u32 MaxSourceSize = 32u * 1024 * 1024;
constexpr u32 MaxPermutations = 256;
// In the USA 1.04 ELF, the two embedded shaders are this far before their EU SELF offsets.
constexpr size_t EbootElfOffsetDelta = 3952;
std::filesystem::path game_directory;

struct CodeIdentity {
    u32 size{};
    u32 crc{};
    u64 digest{};
};

struct CodeLocation {
    u32 file{};
    u32 offset{};
    CodeIdentity identity;
};
static_assert(sizeof(CodeIdentity) == 16 && sizeof(CodeLocation) == 24);

void WriteRecording(std::string_view name, Serialization::Archive& archive) {
    const auto directory = Common::FS::GetUserPath(Common::FS::PathType::UserDir) / "shader-recipes";
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    const auto bytes = archive.TakeOff();
    const Common::FS::IOFile file{directory / name, Common::FS::FileAccessMode::Create};
    if (!file.IsOpen() || file.WriteRaw<u8>(bytes.data(), bytes.size()) != bytes.size()) {
        LOG_WARNING(Render_Vulkan, "Could not record shader recipe {}", name);
    }
}

CodeIdentity Identify(std::span<const u32> code) {
    if (code.empty()) {
        return {};
    }
    return {static_cast<u32>(code.size_bytes()), static_cast<u32>(mz_crc32(
                MZ_CRC32_INIT, reinterpret_cast<const u8*>(code.data()), code.size_bytes())),
            XXH3_64bits(code.data(), code.size_bytes())};
}

void WriteCodeSearch(Serialization::Writer& writer, std::span<const u32> code) {
    writer.Write(Identify(code));
    std::array<u8, CodePrefixSize> prefix{};
    if (!code.empty()) {
        std::memcpy(prefix.data(), code.data(), std::min(code.size_bytes(), prefix.size()));
    }
    writer.Write(prefix.data(), prefix.size());
}

bool IsTessellation(Shader::SwStage stage) {
    return stage == Shader::SwStage::TessellationControl ||
           stage == Shader::SwStage::TessellationEval;
}

bool IsGameShaderFile(std::string_view name) {
    if (name == "eboot.bin") {
        return true;
    }
    if (!name.starts_with("shaders/") || !name.ends_with(".mojo")) {
        return false;
    }
    name.remove_prefix(sizeof("shaders/") - 1);
    return name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-") ==
           std::string_view::npos;
}

class GameShaders {
public:
    explicit GameShaders(const Catalog& catalog)
        : names{catalog.sources}, elf_offset_delta{catalog.elf_offset_delta}, files(names.size()) {}

    std::vector<u32> Read(const CodeLocation& ref) {
        if (!ref.identity.size) {
            return {};
        }
        if (ref.file >= names.size() || ref.identity.size % sizeof(u32)) {
            throw Serialization::CorruptData{};
        }
        auto& bytes = files[ref.file];
        if (!bytes) {
            const Common::FS::IOFile file{game_directory / names[ref.file],
                                          Common::FS::FileAccessMode::Read};
            const auto size = file.GetSize();
            bytes.emplace();
            if (file.IsOpen() && size <= MaxSourceSize) {
                bytes->resize(size);
                if (file.ReadRaw<u8>(bytes->data(), bytes->size()) != bytes->size()) {
                    bytes->clear();
                }
            }
        }
        static constexpr std::array<u8, 4> elf_magic{0x7f, 'E', 'L', 'F'};
        const bool flat_eboot = names[ref.file] == "eboot.bin" && bytes->size() >= elf_magic.size() &&
                                std::equal(elf_magic.begin(), elf_magic.end(), bytes->begin());
        const size_t offset = flat_eboot && ref.offset >= elf_offset_delta
                                  ? ref.offset - elf_offset_delta : ref.offset;
        if (offset > bytes->size() || ref.identity.size > bytes->size() - offset) {
            return {};
        }
        std::vector<u32> code(ref.identity.size / sizeof(u32));
        std::memcpy(code.data(), bytes->data() + offset, ref.identity.size);
        const auto actual = Identify(code);
        if (actual.crc != ref.identity.crc || actual.digest != ref.identity.digest) {
            return {};
        }
        return code;
    }

private:
    const std::vector<std::string>& names;
    const size_t elf_offset_delta;
    std::vector<std::optional<std::vector<u8>>> files;
};

void MaterializeShader(std::vector<u8>&& entry, GameShaders& game, Shader::Pools& pools,
                       const Shader::Profile& profile, bool merge, StageSlots& slots,
                       std::unordered_set<u64>& assigned, NativeFragments& fragments,
                       std::unordered_map<u64, Shader::Info>& program_templates) {
    Serialization::Archive archive{std::move(entry)};
    Serialization::Reader reader{archive};
    CodeLocation source{}, geometry_source{};
    u64 program_hash{};
    u32 permutation{};
    Shader::RuntimeInfo runtime{};
    Shader::Backend::Bindings start{};
    std::vector<u32> user_data, flat_user_data;
    std::vector<ImageMappings::Range> image_mappings;
    reader.Read(source);
    reader.Read(geometry_source);
    u32 slot_size{};
    reader.Read(slot_size);
    const auto* slot = reader.Borrow(slot_size);
    Serialization::Archive slot_archive{std::vector<u8>{slot, slot + slot_size}};
    Shader::StageSpecialization spec{};
    spec.Deserialize(slot_archive);
    reader.Read(program_hash);
    reader.Read(permutation);
    reader.Read(runtime);
    reader.Read(start);
    reader.Read(user_data);
    reader.Read(flat_user_data);
    reader.Read(image_mappings);
    if (runtime.hw_stage > Shader::HwStage::Compute ||
        runtime.sw_stage >= Shader::SwStage::NumLogicalStages || !program_hash ||
        permutation >= MaxPermutations || user_data.size() != Shader::ShaderParams::NumShaderUserData ||
        flat_user_data.empty() || flat_user_data.size() > (1u << 16) ||
        spec.runtime_info.hw_stage != runtime.hw_stage ||
        spec.runtime_info.sw_stage != runtime.sw_stage) {
        throw Serialization::CorruptData{};
    }

    const bool adapted = AdaptFragmentClipDistance(runtime, spec.runtime_info,
                                                   profile.needs_clip_distance_emulation);
    const bool native_fragment = !profile.needs_clip_distance_emulation &&
                                 runtime.hw_stage == Shader::HwStage::Fragment &&
                                 runtime.sw_stage == Shader::SwStage::Fragment;
    if (adapted) {
        slot_archive = {};
        spec.Serialize(slot_archive);
    }
    const auto expected_spec = slot_archive.TakeOff();
    const u64 original_slot = HashCombine(program_hash, u64(permutation));
    u64 output_slot = original_slot;
    if (merge) {
        // A live draw can already have assigned this slot to a different specialization.
        // Keep its shader and every pipeline that refers to it.
        bool available = false;
        for (u32 i = 0; i < MaxPermutations; ++i) {
            const u32 candidate = (permutation + i) % MaxPermutations;
            const u64 key = HashCombine(program_hash, u64(candidate));
            if (assigned.contains(key)) {
                continue;
            }
            Shader::Info cached_info{};
            std::vector<u32> cached_code;
            const auto state = CheckRecipeSlot(program_hash, candidate, expected_spec, profile,
                                               cached_info, cached_code);
            if (cached_info.pgm_hash == program_hash) {
                program_templates.try_emplace(program_hash, std::move(cached_info));
            }
            if (state == RecipeSlot::Matches) {
                if (native_fragment) {
                    fragments.Add(program_hash, candidate, key, expected_spec, cached_code, adapted);
                }
                slots.emplace(original_slot, key);
                assigned.insert(key);
                return;
            }
            if (state == RecipeSlot::Empty) {
                output_slot = key;
                permutation = candidate;
                available = true;
                break;
            }
        }
        if (!available) {
            return;
        }
    }

    auto code = game.Read(source);
    auto geometry = game.Read(geometry_source);
    if (code.empty() || (geometry_source.identity.size && geometry.empty())) {
        return;
    }
    if (runtime.hw_stage == Shader::HwStage::Geometry) {
        runtime.hw.gs.vs_copy = geometry;
    }
    const std::span<const u32, Shader::ShaderParams::NumShaderUserData> shader_ud{user_data};
    Shader::Info info{runtime.hw_stage, runtime.sw_stage, {shader_ud, code, program_hash}};
    info.replay_flat_user_data = flat_user_data;
    Shader::Gcn::FetchShaderSnapshot fetch{&info};
    u8 has_fetch{};
    reader.Read(has_fetch);
    if (has_fetch) {
        fetch.fetch.emplace().Deserialize(archive);
        reader.Read(fetch.buffers);
        if (fetch.buffers.size() != fetch.fetch->attributes.size()) {
            throw Serialization::CorruptData{};
        }
    }
    Shader::TessellationDataConstantBuffer tess_constants{};
    if (IsTessellation(runtime.sw_stage)) {
        reader.Read(tess_constants);
        info.replay_tess_constants = &tess_constants;
    }
    if (!archive.IsEoS()) {
        throw Serialization::CorruptData{};
    }

    const Shader::Gcn::ScopedFetchShaderSnapshot fetch_scope{fetch};
    ImageMappings image_scope{ImageMappings::Mode::Replay, std::move(image_mappings)};
    const auto ir = Shader::TranslateProgram(code, pools, info, runtime, profile);
    auto bindings = start;
    auto spirv = Shader::Backend::SPIRV::EmitSPIRV(profile, runtime, ir, bindings);
    if (native_fragment) {
        fragments.Add(program_hash, permutation, output_slot, expected_spec, spirv, adapted);
    }
    RegisterShaderBinary(std::move(spirv), info, permutation);

    // Live lookups use the first translation of a program as their resource template.
    // Keep that template and the recorded lookup state at each original permutation index.
    info.user_data = {};
    info.replay_flat_user_data = {};
    info.replay_tess_constants = nullptr;
    const auto& base = program_templates.try_emplace(program_hash, std::move(info)).first->second;
    RegisterShaderMeta(base, spec.fetch_shader_data, spec, output_slot, permutation);
    slots.emplace(original_slot, output_slot);
    assigned.insert(output_slot);
}

} // namespace

thread_local ImageMappings* ImageMappings::active{};

ImageMappings::ImageMappings(Mode mode, std::vector<Range> ranges)
    : previous{active}, mode{mode}, ranges{std::move(ranges)} {
    if (mode != Mode::Disabled) {
        active = this;
    }
}

ImageMappings::~ImageMappings() {
    active = previous;
}

bool ImageMappings::Contains(VAddr address, u64 size) {
    const Range range{address, size};
    if (mode == Mode::Replay) {
        return std::ranges::contains(ranges, range);
    }
    const bool mapped = runtime_memory_is_mapped(address, size) != 0;
    if (mapped && !std::ranges::contains(ranges, range)) {
        ranges.push_back(range);
    }
    return mapped;
}

bool Recording() {
    static const bool enabled = [] {
        const char* value = std::getenv("TEARAWAY_RECORD_SHADER_RECIPES");
        return value && std::string_view{value} == "1";
    }();
    return enabled;
}

void Record(const Shader::Info& info, const Shader::RuntimeInfo& runtime,
            const Shader::Backend::Bindings& bindings, std::span<const u32> code, u32 permutation,
            std::span<const ImageMappings::Range> image_mappings) {
    // The local capture includes short search prefixes. The catalog builder replaces them
    // with file offsets so the shipped data contains no GCN instructions.
    Serialization::Archive archive;
    Serialization::Writer writer{archive};
    writer.Write(RecipeVersion);
    WriteCodeSearch(writer, code);

    Shader::RuntimeInfo recorded = runtime;
    std::span<const u32> geometry_copy;
    if (runtime.hw_stage == Shader::HwStage::Geometry) {
        geometry_copy = runtime.hw.gs.vs_copy;
        recorded.hw.gs.vs_copy = {};
    }
    WriteCodeSearch(writer, geometry_copy);
    writer.Write(info.pgm_hash);
    writer.Write(permutation);
    writer.Write(recorded);
    writer.Write(bindings);
    writer.Write(info.UserData());
    // Per-draw layer descriptors follow the canonical walker output only at run time.
    writer.Write(info.FlatUserData().first(info.srt_info.flattened_bufsize_dw));
    writer.Write(image_mappings);

    Shader::Gcn::FetchShaderSnapshot fetch;
    fetch.Capture(info);
    writer.Write(u8(fetch.fetch.has_value()));
    if (fetch.fetch) {
        fetch.fetch->Serialize(archive);
        writer.Write(fetch.buffers);
    }
    if (IsTessellation(runtime.sw_stage)) {
        Shader::TessellationDataConstantBuffer constants{};
        info.ReadTessConstantBuffer(constants);
        writer.Write(constants);
    }

    WriteRecording(fmt::format("{:#018x}_{}.capture", info.pgm_hash, permutation), archive);
}

void RecordSlot(u64 key, const Shader::StageSpecialization& spec) {
    Serialization::Archive archive;
    auto recorded = spec;
    if (recorded.runtime_info.hw_stage == Shader::HwStage::Geometry) {
        recorded.runtime_info.hw.gs.vs_copy = {};
    }
    recorded.Serialize(archive);
    WriteRecording(fmt::format("{:#018x}.slot", key), archive);
}

void SetGameDirectory(const char* root) {
    game_directory.clear();
    if (root) {
        const std::string_view text{root};
        game_directory = std::filesystem::path(std::u8string(text.begin(), text.end()));
    }
}

std::optional<Catalog> LoadCatalog(std::string_view version) {
    if (game_directory.empty() || Recording() || (version != "1.00" && version != "1.04")) {
        return std::nullopt;
    }
    const bool updated = version == "1.04";
    const auto* begin = updated ? tearaway_shader_catalog_104 : tearaway_shader_catalog_100;
    const auto* end = updated ? tearaway_shader_catalog_104_end : tearaway_shader_catalog_100_end;
    try {
        const auto size = reinterpret_cast<std::uintptr_t>(end) - reinterpret_cast<std::uintptr_t>(begin);
        u32 expanded_size{};
        if (size <= sizeof(expanded_size)) {
            throw Serialization::CorruptData{};
        }
        std::memcpy(&expanded_size, begin, sizeof(expanded_size));
        if (expanded_size > MaxCatalogSize) {
            throw Serialization::CorruptData{};
        }
        std::vector<u8> bytes(expanded_size);
        mz_ulong expanded = expanded_size;
        const auto compressed = begin + sizeof(expanded_size);
        if (mz_uncompress(bytes.data(), &expanded, compressed, size - sizeof(expanded_size)) !=
                MZ_OK ||
            expanded != expanded_size) {
            throw Serialization::CorruptData{};
        }

        const u64 digest = XXH3_64bits(bytes.data(), bytes.size());
        Serialization::Archive archive{std::move(bytes)};
        Serialization::Reader reader{archive};
        std::array<char, 4> magic{};
        u32 format_version{}, num_sources{}, num_shaders{}, num_pipelines{};
        reader.Read(magic.data(), magic.size());
        reader.Read(format_version);
        reader.Read(num_sources);
        reader.Read(num_shaders);
        reader.Read(num_pipelines);
        if (magic != std::array{'T', 'W', 'S', 'R'} || format_version != CatalogVersion ||
            !num_sources || !num_shaders || !num_pipelines ||
            u64{num_sources} + num_shaders + num_pipelines > archive.Remaining() / sizeof(u32)) {
            throw Serialization::CorruptData{};
        }

        Catalog catalog;
        catalog.digest = digest;
        catalog.elf_offset_delta = updated ? EbootElfOffsetDelta : 0;
        for (u32 i = 0; i < num_sources; ++i) {
            auto& name = catalog.sources.emplace_back();
            reader.Read(name);
            if (!IsGameShaderFile(name)) {
                throw Serialization::CorruptData{};
            }
        }
        const auto read_entries = [&](u32 count, auto& entries) {
            for (u32 i = 0; i < count; ++i) {
                u32 entry_size{};
                reader.Read(entry_size);
                const auto* entry = reader.Borrow(entry_size);
                entries.emplace_back(entry, entry + entry_size);
            }
        };
        read_entries(num_shaders, catalog.shaders);
        read_entries(num_pipelines, catalog.pipelines);
        if (!archive.IsEoS()) {
            throw Serialization::CorruptData{};
        }
        return catalog;
    } catch (const Serialization::CorruptData& error) {
        LOG_WARNING(Render_Vulkan, "Shader catalog: {}", error.what());
    }
    return std::nullopt;
}

StageSlots MaterializeShaders(Catalog& catalog, Shader::Pools& pools, const Shader::Profile& profile,
                              bool merge, const std::function<void()>& progress) {
    GameShaders game{catalog};
    std::unordered_map<u64, Shader::Info> program_templates;
    std::unordered_set<u64> assigned;
    NativeFragments fragments;
    StageSlots slots;
    for (auto& entry : catalog.shaders) {
        try {
            MaterializeShader(std::move(entry), game, pools, profile, merge, slots, assigned, fragments,
                              program_templates);
        } catch (const std::exception& error) {
            LOG_WARNING(Render_Vulkan, "Shader recipe left to the game: {}", error.what());
        }
        progress();
    }
    catalog.native_fragments = fragments.Equivalents();
    return slots;
}

} // namespace Vulkan::ShaderRecipes

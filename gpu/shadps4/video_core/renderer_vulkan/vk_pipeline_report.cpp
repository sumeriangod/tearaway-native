// SPDX-License-Identifier: GPL-2.0-or-later

#include "aln_pipeline_report.h"

#include <fstream>
#include <map>
#include <set>
#include <unordered_map>

#include "common/hash.h"
#include "common/path_util.h"
#include "common/serdes.h"
#include "video_core/renderer_vulkan/vk_pipeline_serialization.h"
#include "video_core/renderer_vulkan/vk_shader_recipes.h"

namespace AlnPipelineReport {
namespace {

namespace Policy = PipelineCachePolicy;
using Serialization::Archive;
using Serialization::CorruptData;
using Serialization::Reader;
using Serialization::Writer;
using Vulkan::GraphicsPipeline;
using Vulkan::GraphicsPipelineKey;
using Vulkan::MaxShaderStages;

static_assert(KeyLayout == Serialization::PipelineKeyVersion && MaxShaderStages == 6);
constexpr std::size_t MaxCacheKeys = 16384;
constexpr std::size_t MaxMetaBytes = 256 * 1024;
constexpr std::size_t MaxKeyBytes = 64 * 1024;
constexpr std::size_t MaxCatalogSlot = 256;

std::vector<u8> ReadBlob(const std::filesystem::path& path, size_t limit) {
    std::error_code error;
    if (!std::filesystem::is_regular_file(std::filesystem::symlink_status(path, error))) {
        return {};
    }
    std::ifstream stream(path, std::ios::binary | std::ios::ate);
    const auto size = stream.tellg();
    if (size <= 0 || size > std::streamoff(limit)) {
        return {};
    }
    std::vector<u8> bytes(static_cast<size_t>(size));
    stream.seekg(0);
    if (!stream.read(reinterpret_cast<char*>(bytes.data()), size) || !Policy::Unseal(bytes)) {
        return {};
    }
    return bytes;
}

bool CacheForBuild(const std::filesystem::path& folder, std::string_view title,
                   std::string_view version) {
    const auto identity = Policy::DecodeStoreIdentity(ReadBlob(folder / "identity.bin", 128));
    if (!identity) {
        return false;
    }
    std::string compatible{version};
    if (version == "1.00") {
        compatible += "-depth-of-field";
    }
    const auto game = Policy::GameIdentity(title, compatible);
    const auto native = Policy::GameIdentity(title, compatible + "-native-clip");
    return (identity->game == game || identity->game == native) &&
           identity->shader_binary_version == Serialization::ShaderBinaryVersion &&
           identity->shader_meta_version == Serialization::ShaderMetaVersion &&
           identity->pipeline_key_version == KeyLayout;
}

using SlotMap = std::unordered_map<u64, Stage>;
using StageSignature = std::pair<u64, u64>;

u64 SpecializationId(Shader::StageSpecialization spec) {
    // The geometry copy shader is represented by the program ID. Its pointer is session-local.
    if (spec.runtime_info.hw_stage == Shader::HwStage::Geometry) {
        spec.runtime_info.hw.gs.vs_copy = {};
    }
    Archive canonical;
    spec.Serialize(canonical);
    const auto bytes = canonical.TakeOff();
    return XXH3_64bits(bytes.data(), bytes.size());
}

Stage ReadStage(const std::filesystem::path& folder, u64 slot,
                const std::map<StageSignature, u64>& catalog_slots) {
    Archive archive{ReadBlob(folder / fmt::format("0x{:016x}.meta", slot), MaxMetaBytes)};
    Reader read{archive};
    u32 meta_version{}, binary_version{};
    u64 stored_slot{}, permutation{};
    read.Read(meta_version);
    read.Read(binary_version);
    read.Read(stored_slot);
    read.Read(permutation);
    if (meta_version != Serialization::ShaderMetaVersion ||
        binary_version != Serialization::ShaderBinaryVersion || stored_slot != slot ||
        permutation >= MaxCatalogSlot) {
        throw CorruptData{};
    }
    Shader::StageSpecialization spec{};
    spec.Deserialize(archive);
    // Read the ID only. The rest of the metadata can contain compiled walker code.
    const auto* persistent = read.Borrow(sizeof(Shader::InfoPersistent));
    const Shader::InfoPersistent layout{};
    const auto offset = reinterpret_cast<const u8*>(&layout.pgm_hash) -
                        reinterpret_cast<const u8*>(&layout);
    u64 program{};
    std::memcpy(&program, persistent + offset, sizeof(program));
    if (!program || HashCombine(program, permutation) != slot) {
        throw CorruptData{};
    }
    const auto specialization = SpecializationId(spec);
    const auto known = catalog_slots.find({program, specialization});
    return {program, specialization, known == catalog_slots.end() ? 0 : known->second};
}

struct Decoded {
    Recipe recipe;
    std::array<u64, MaxShaderStages> slots{};
};

Decoded DecodePipeline(std::vector<u8> bytes) {
    Archive archive{std::move(bytes)};
    Reader read{archive};
    u32 version{}, compute{};
    read.Read(version);
    read.Read(compute);
    if (version != KeyLayout || compute > 1) {
        throw CorruptData{};
    }
    Decoded decoded;
    decoded.recipe.compute = compute != 0;
    if (compute) {
        read.Read(decoded.slots.back());
        if (!decoded.slots.back() || !archive.IsEoS()) {
            throw CorruptData{};
        }
        return decoded;
    }
    GraphicsPipelineKey key;
    key.Deserialize(archive);
    GraphicsPipeline::SerializationSupport support;
    support.Deserialize(archive);
    if (!archive.IsEoS() || key.motion_vectors || key.stage_hashes.back() != 0 ||
        !key.stage_hashes[u32(Shader::SwStage::Vertex)]) {
        throw CorruptData{};
    }
    std::ranges::copy(key.stage_hashes, decoded.slots.begin());

    // Encode only pipeline state. The cache's inactive vertex slots, Vk pointers, and auxiliary
    // shader instructions never leave the device.
    GraphicsPipelineKey clean;
    clean.vertex_buffer_formats = key.vertex_buffer_formats;
    clean.patch_control_points = key.patch_control_points;
    clean.num_color_attachments = key.num_color_attachments;
    for (size_t i = 0; i < clean.color_buffers.size(); ++i) {
        const auto& from = key.color_buffers[i];
        auto& to = clean.color_buffers[i];
        to.data_format = from.data_format;
        to.num_format = from.num_format;
        to.num_conversion = from.num_conversion;
        to.export_format = from.export_format;
        to.blend_self_scale = from.blend_self_scale;
        to.swizzle = from.swizzle;
    }
    clean.blend_controls = key.blend_controls;
    clean.write_masks = key.write_masks;
    clean.cb_shader_mask = key.cb_shader_mask;
    clean.logic_op = key.logic_op;
    clean.num_samples = key.num_samples;
    clean.depth_samples = key.depth_samples;
    clean.color_samples = key.color_samples;
    clean.mrt_mask = key.mrt_mask;
    clean.z_format = key.z_format;
    clean.stencil_format = key.stencil_format;
    clean.depth_clamp_enable = key.depth_clamp_enable;
    clean.prim_type = key.prim_type;
    clean.polygon_mode = key.polygon_mode;
    clean.clip_space = key.clip_space;
    clean.provoking_vtx_last = key.provoking_vtx_last;
    clean.depth_clip_enable = key.depth_clip_enable;

    Archive state;
    Writer write{state};
    const auto* key_bytes = reinterpret_cast<const u8*>(&clean);
    write.Write(key_bytes + sizeof(clean.stage_hashes), sizeof(clean) - sizeof(clean.stage_hashes));
    write.Write(support.vertex_attributes);
    write.Write(support.vertex_bindings);
    write.Write(support.divisors);
    const auto& samples = support.multisampling;
    write.Write(u32(samples.rasterizationSamples));
    write.Write(u32(samples.sampleShadingEnable));
    write.Write(samples.minSampleShading);
    write.Write(u32(samples.alphaToCoverageEnable));
    write.Write(u32(samples.alphaToOneEnable));
    for (const auto* aux : {&support.tcs, &support.tes}) {
        write.Write(aux->empty() ? u64{0} : XXH3_64bits(aux->data(), aux->size() * sizeof(u32)));
    }
    decoded.recipe.state = state.TakeOff();
    return decoded;
}

using Signature = std::pair<std::array<StageSignature, MaxShaderStages>, std::vector<u8>>;

Signature Identify(const Recipe& recipe) {
    Signature result;
    for (size_t i = 0; i < recipe.stages.size(); ++i) {
        result.first[i] = {recipe.stages[i].program, recipe.stages[i].specialization};
    }
    result.second = recipe.state;
    return result;
}

// The same shader may have a different permutation index in the player's cache.
void CatalogStages(const Vulkan::ShaderRecipes::Catalog& catalog, bool native_clip, SlotMap& stages,
                   std::map<StageSignature, u64>& slots) {
    for (const auto& entry : catalog.shaders) {
        Archive archive{std::vector<u8>(entry)};
        Reader read{archive};
        archive.Advance(48); // Two CodeLocation values.
        u32 slot_size{};
        read.Read(slot_size);
        const auto* data = read.Borrow(slot_size);
        u64 program{};
        u32 index{};
        Shader::RuntimeInfo runtime{};
        read.Read(program);
        read.Read(index);
        read.Read(runtime);
        Archive slot{std::vector<u8>{data, data + slot_size}};
        Shader::StageSpecialization spec{};
        spec.Deserialize(slot);
        if (native_clip) {
            Vulkan::ShaderRecipes::AdaptFragmentClipDistance(runtime, spec.runtime_info, false);
        }
        const u64 id = HashCombine(program, u64(index));
        const u64 specialization = SpecializationId(spec);
        stages.emplace(id, Stage{program, specialization, id});
        slots.try_emplace({program, specialization}, id);
    }
}

} // namespace

Scan Read(const std::filesystem::path& user, std::string_view title, std::string_view version,
          const std::function<bool()>& stop) {
    Scan result;
    if ((title != "CUSA00562" && title != "CUSA01607") ||
        (version != "1.00" && version != "1.04")) {
        result.status = ScanStatus::IncompatibleCache;
        return result;
    }
    const auto folder = user / Common::FS::CACHE_DIR / Policy::CacheFolderName(title, version);
    std::error_code error;
    if (!std::filesystem::is_directory(std::filesystem::symlink_status(folder, error))) {
        return result;
    }
    if (!CacheForBuild(folder, title, version)) {
        result.status = ScanStatus::IncompatibleCache;
        return result;
    }
    auto catalog = Vulkan::ShaderRecipes::ReadEmbeddedCatalog(version);
    if (!catalog) {
        result.status = ScanStatus::Unreadable;
        return result;
    }
    result.catalog = catalog->digest;
    std::set<Signature> known;
    std::map<StageSignature, u64> catalog_slots;
    try {
        for (const bool native_clip : {false, true}) {
            SlotMap catalog_stages;
            CatalogStages(*catalog, native_clip, catalog_stages, catalog_slots);
            for (auto bytes : catalog->pipelines) {
                if (stop && stop()) return {};
                if (!Policy::Unseal(bytes)) {
                    throw CorruptData{};
                }
                auto decoded = DecodePipeline(std::move(bytes));
                for (size_t i = 0; i < decoded.slots.size(); ++i) {
                    if (const auto stage = decoded.slots[i]) {
                        decoded.recipe.stages[i] = catalog_stages.at(stage);
                    }
                }
                known.insert(Identify(decoded.recipe));
            }
        }
    } catch (const std::exception&) {
        result.status = ScanStatus::Unreadable;
        return result;
    }

    std::vector<std::filesystem::path> keys;
    for (std::filesystem::directory_iterator it(folder, error), end; !error && it != end;
         it.increment(error)) {
        if (stop && stop()) return {};
        if (it->path().extension() == ".key") {
            keys.push_back(it->path());
            if (keys.size() > MaxCacheKeys) {
                result.status = ScanStatus::Unreadable;
                return result;
            }
        }
    }
    if (error) {
        result.status = ScanStatus::Unreadable;
        return result;
    }
    std::ranges::sort(keys);
    SlotMap cache_stages;
    for (const auto& path : keys) {
        if (stop && stop()) return {};
        try {
            auto decoded = DecodePipeline(ReadBlob(path, MaxKeyBytes));
            for (size_t i = 0; i < decoded.slots.size(); ++i) {
                if (const auto slot = decoded.slots[i]) {
                    auto [it, insert] = cache_stages.try_emplace(slot);
                    if (insert) {
                        it->second = ReadStage(folder, slot, catalog_slots);
                    }
                    if (!it->second.program) {
                        throw CorruptData{};
                    }
                    decoded.recipe.stages[i] = it->second;
                }
            }
            if (known.insert(Identify(decoded.recipe)).second) {
                result.recipes.push_back(std::move(decoded.recipe));
            }
        } catch (const std::exception&) {
            ++result.skipped;
        }
    }
    result.status = ScanStatus::Ready;
    return result;
}

} // namespace AlnPipelineReport

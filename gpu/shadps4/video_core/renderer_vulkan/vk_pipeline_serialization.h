// SPDX-FileCopyrightText: Copyright 2025 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <filesystem>
#include <optional>
#include <span>

#include "shader_recompiler/frontend/fetch_shader.h"
#include "video_core/pipeline_cache_policy.h"
#include "video_core/renderer_vulkan/vk_pipeline_cache.h"
#include "video_core/renderer_vulkan/vk_shader_util.h"

namespace Serialization {
// Rebuild cached shaders compiled before the depth-of-field mask bounds fix.
inline constexpr u32 ShaderBinaryVersion = 23;
// Increment when the corresponding cache layout changes.
inline constexpr u32 ShaderMetaVersion = 13;
inline constexpr u32 PipelineKeyVersion = 11;
} // namespace Serialization

namespace Vulkan {

namespace PipelineBinaryCache {
using Key = std::vector<u8>;
struct Binary {
    Key key;
    std::vector<u8> data;
};
constexpr size_t MaxFileSize = 64 * 1024 * 1024;
constexpr u32 MaxBinaries = 32;

std::vector<u8> Encode(const Key& global, const Key& pipeline, u64 graphics_hash,
                       const std::vector<Binary>& binaries);
std::optional<std::vector<Binary>> Decode(std::span<const u8> bytes, const Key& global,
                                          const Key& pipeline, u64 graphics_hash);
bool Save(const std::filesystem::path& file, std::span<const u8> bytes);
std::optional<std::vector<Binary>> Load(const std::filesystem::path& file, const Key& global,
                                        const Key& pipeline, u64 graphics_hash);
} // namespace PipelineBinaryCache

PipelineCachePolicy::Digest128 HashSpirv(std::span<const u32> spv);

vk::ResultValue<vk::UniquePipeline> CreateCachedGraphicsPipeline(
    vk::Device device, vk::PipelineCache cache, const vk::GraphicsPipelineCreateInfo& info,
    const GraphicsPipelineKey& key, const vk::PipelineBinaryKeyKHR& global_key,
    const std::filesystem::path& directory, PipelineCachePolicy::Digest128 digest = {});
vk::ResultValue<vk::UniquePipeline> CreateCachedComputePipeline(
    vk::Device device, vk::PipelineCache cache, const vk::ComputePipelineCreateInfo& info,
    const ComputePipelineKey& key, const vk::PipelineBinaryKeyKHR& global_key,
    const std::filesystem::path& directory, PipelineCachePolicy::Digest128 digest = {});
void ReportPipelineBinaryCache();

void RegisterPipelineData(const ComputePipelineKey& key,
                          ComputePipeline::SerializationSupport& sdata);
void RegisterPipelineData(const GraphicsPipelineKey& key, u64 hash,
                          GraphicsPipeline::SerializationSupport& sdata);
void RegisterShaderMeta(const Shader::Info& info,
                        const std::optional<Shader::Gcn::FetchShaderData>& fetch_shader_data,
                        const Shader::StageSpecialization& spec, size_t perm_hash, size_t perm_idx);
void RegisterShaderBinary(std::vector<u32>&& spv, const Shader::Info& info, size_t perm_idx);

enum class RecipeSlot { Empty, Matches, Occupied };
RecipeSlot CheckRecipeSlot(u64 program_hash, size_t permutation, std::span<const u8> expected_spec,
                           const Shader::Profile& profile, Shader::Info& cached_info,
                           std::vector<u32>& cached_code);

} // namespace Vulkan

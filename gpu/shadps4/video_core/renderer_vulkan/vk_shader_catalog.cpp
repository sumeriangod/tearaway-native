// SPDX-License-Identifier: GPL-2.0-or-later
#include <array>
#include <cstring>
#include <miniz.h>
#include <xxhash.h>

#include "common/logging/log.h"
#include "common/serdes.h"
#include "video_core/renderer_vulkan/vk_shader_recipes.h"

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

constexpr u32 CatalogVersion = 4;
constexpr u32 MaxCatalogSize = 16u * 1024 * 1024;
// In the USA 1.04 ELF, the two embedded shaders are this far before their EU SELF offsets.
constexpr size_t EbootElfOffsetDelta = 3952;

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

} // namespace

std::optional<Catalog> ReadEmbeddedCatalog(std::string_view version) {
    if (version != "1.00" && version != "1.04") {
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

} // namespace Vulkan::ShaderRecipes

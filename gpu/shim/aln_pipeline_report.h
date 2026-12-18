// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string_view>
#include <vector>

namespace AlnPipelineReport {

inline constexpr std::size_t PipelinesPerBatch = 16;
inline constexpr std::size_t MaxBodyBytes = 64 * 1024;
inline constexpr unsigned Format = 1;
inline constexpr unsigned KeyLayout = 11;

struct Stage {
    std::uint64_t program{};
    std::uint64_t specialization{};
    std::uint64_t catalog_slot{};
};

struct Recipe {
    bool compute{};
    // PS, HS, DS, VS, GS, CS. Compute records only use the final slot.
    std::array<Stage, 6> stages{};
    std::vector<std::uint8_t> state;
};

enum class ScanStatus { Ready, NoCache, IncompatibleCache, Unreadable };

struct Scan {
    ScanStatus status = ScanStatus::NoCache;
    std::uint64_t catalog{};
    std::size_t skipped{};
    std::vector<Recipe> recipes;
};

/// Read the installed build's compatible cache. No Vulkan instance or writes to the cache.
Scan Read(const std::filesystem::path& user, std::string_view title, std::string_view version,
          const std::function<bool()>& stop = {});

} // namespace AlnPipelineReport

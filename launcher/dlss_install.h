#pragma once

#include <filesystem>
#include <string>

namespace trg {
class Task;
}

namespace aln {

inline constexpr char kDlssRuntimeName[] = "nvngx_dlss.dll";
inline constexpr char kDlssBridgeName[] = "tearaway_dlss.dll";
inline constexpr char kDlssLicenseUrl[] = "https://github.com/NVIDIA/DLSS/blob/v310.9.16/LICENSE.txt";

// Installs the pinned NVIDIA runtime next to the executable. Returns an error or an empty string on success.
std::string InstallDlssRuntime(const std::filesystem::path& directory, trg::Task& task);

} // namespace aln

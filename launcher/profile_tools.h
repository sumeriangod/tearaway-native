#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "incident_report.h"

namespace aln {

inline constexpr char kSaveBackupsFolder[] = "backups";

struct ProfileToolResult {
    std::filesystem::path path;
    std::string error;
};

ProfileToolResult BackUpSaves(const std::filesystem::path& user);
ProfileToolResult RestoreSaves(const std::filesystem::path& user, const std::filesystem::path& backup);
ProfileToolResult ExportDiagnostics(const std::filesystem::path& user, const std::filesystem::path& logs,
                                    const std::filesystem::path& running_log, const ReportFacts& facts,
                                    const std::vector<std::filesystem::path>& private_paths);

} // namespace aln

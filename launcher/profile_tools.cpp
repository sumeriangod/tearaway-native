#include "profile_tools.h"

#include <cerrno>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <string_view>
#include <system_error>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "aln_launcher.h"
#include "utf8.h"

namespace aln {
namespace fs = std::filesystem;
namespace {

constexpr char kSaveData[] = "savedata";
constexpr char kRollback[] = ".savedata-rollback";
constexpr char kBackupMarker[] = ".tearaway-save-backup";
constexpr std::string_view kBackupFormat = "Tearaway Native save backup 1";
constexpr char kProfileUnavailable[] = "The user folder could not be opened.";
constexpr char kCloseGame[] = "Close the game and wait for any other save operation to finish.";
constexpr char kSaveLocationError[] = "The saves or backup folder is unavailable.";

fs::file_status Status(const fs::path& path, std::error_code& ec) {
    const auto status = fs::symlink_status(path, ec);
    if (ec == std::errc::no_such_file_or_directory) ec.clear();
    return status;
}

bool PlainNode(const fs::path& path) {
#ifdef _WIN32
    const DWORD attributes = GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_REPARSE_POINT);
#else
    (void)path;
    return true;
#endif
}

bool PlainDirectory(const fs::path& path) {
    std::error_code ec;
    return fs::is_directory(Status(path, ec)) && !ec && PlainNode(path);
}

fs::path ProfileRoot(const fs::path& user, std::error_code& ec) {
    fs::create_directories(user, ec);
    if (ec) return {};
    return fs::canonical(user, ec);
}

// The game holds a shared lock for its lifetime. Backups and restores take an exclusive lock.
class SaveLock {
public:
    ~SaveLock() { Close(); }

    const char* Acquire(const fs::path& root, bool exclusive) {
        const fs::path file = root / ".savedata.lock";
#ifdef _WIN32
        handle_ = CreateFileW(file.c_str(), GENERIC_READ, exclusive ? 0 : FILE_SHARE_READ, nullptr, OPEN_ALWAYS,
                              FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        if (handle_ == INVALID_HANDLE_VALUE) {
            return GetLastError() == ERROR_SHARING_VIOLATION ? kCloseGame : kProfileUnavailable;
        }
        BY_HANDLE_FILE_INFORMATION info{};
        if (GetFileInformationByHandle(handle_, &info) &&
            !(info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY))) {
            return nullptr;
        }
#else
        fd_ = open(file.c_str(), O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK, 0600);
        struct stat info{};
        if (fd_ >= 0 && fstat(fd_, &info) == 0 && S_ISREG(info.st_mode)) {
            if (flock(fd_, (exclusive ? LOCK_EX : LOCK_SH) | LOCK_NB) == 0) return nullptr;
            const bool busy = errno == EWOULDBLOCK;
            Close();
            return busy ? kCloseGame : kProfileUnavailable;
        }
#endif
        Close();
        return kProfileUnavailable;
    }

    void Close() {
#ifdef _WIN32
        if (handle_ != INVALID_HANDLE_VALUE) CloseHandle(handle_);
        handle_ = INVALID_HANDLE_VALUE;
#else
        if (fd_ >= 0) close(fd_);
        fd_ = -1;
#endif
    }

private:
#ifdef _WIN32
    HANDLE handle_ = INVALID_HANDLE_VALUE;
#else
    int fd_ = -1;
#endif
};

fs::path MakeDatedFolder(const fs::path& parent, std::string_view prefix, std::error_code& ec) {
    fs::create_directory(parent, ec);
    if (ec || !PlainDirectory(parent)) {
        if (!ec) ec = std::make_error_code(std::errc::not_a_directory);
        return {};
    }
    const std::time_t now = std::time(nullptr);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    char time[32];
    std::strftime(time, sizeof(time), "%Y-%m-%d_%H-%M-%S", &local);
    const std::string name = std::string(prefix) + time;
    for (unsigned number = 1; !ec; ++number) {
        const fs::path folder = parent / (number == 1 ? name : name + "-" + std::to_string(number));
        if (fs::create_directory(folder, ec)) return folder;
    }
    return {};
}

bool CopySaves(const fs::path& source, const fs::path& dest) {
    if (!PlainDirectory(source)) return false;
    std::error_code ec;
    if (!fs::create_directory(dest, ec)) return false;
    bool has_file = false;
    for (fs::recursive_directory_iterator it(source, ec), end; !ec && it != end; it.increment(ec)) {
        const auto status = it->symlink_status(ec);
        if (ec || !PlainNode(it->path())) return false;
        const fs::path target = dest / it->path().lexically_relative(source);
        if (fs::is_directory(status)) {
            fs::create_directory(target, ec);
        } else if (fs::is_regular_file(status)) {
            fs::copy_file(it->path(), target, ec);
            if (ec) return false;
            const auto time = fs::last_write_time(it->path(), ec);
            if (ec) return false;
            fs::last_write_time(target, time, ec);
            has_file = true;
        } else {
            return false;
        }
    }
    return !ec && has_file;
}

bool WriteText(const fs::path& file, std::string_view text) {
    std::ofstream out(file, std::ios::binary);
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    out.close();
    return bool(out);
}

bool IsBackup(const fs::path& folder) {
    if (!PlainDirectory(folder)) return false;
    const fs::path marker = folder / kBackupMarker;
    std::error_code ec;
    if (!fs::is_regular_file(Status(marker, ec)) || ec || !PlainNode(marker) ||
        fs::file_size(marker, ec) != kBackupFormat.size() || ec) return false;
    std::ifstream in(marker, std::ios::binary);
    std::string contents(kBackupFormat.size(), '\0');
    return bool(in.read(contents.data(), static_cast<std::streamsize>(contents.size()))) &&
           contents == kBackupFormat;
}

// A crash can interrupt the two renames. A missing live folder means the old saves still need to go back.
bool RecoverIfMissing(const fs::path& root, std::error_code& ec) {
    const auto previous = Status(root / kRollback, ec);
    if (ec || !fs::exists(previous)) return !ec;
    const auto live = Status(root / kSaveData, ec);
    if (ec || fs::exists(live)) return !ec;
    if (!PlainDirectory(root / kRollback)) return false;
    fs::rename(root / kRollback, root / kSaveData, ec);
    return !ec;
}

fs::path ArchivePrevious(const fs::path& root, std::error_code& ec) {
    const auto folder = MakeDatedFolder(root / kSaveBackupsFolder, "Before restore ", ec);
    if (folder.empty()) return {};
    if (WriteText(folder / kBackupMarker, kBackupFormat)) {
        fs::rename(root / kRollback, folder / kSaveData, ec);
        if (!ec) return folder;
    }
    // This folder was just created here. The old saves are still in the rollback folder.
    std::error_code ignored;
    fs::remove(folder / kBackupMarker, ignored);
    fs::remove(folder, ignored);
    return {};
}

void RemoveStaging(const fs::path& folder) {
    // Only directories reserved by MakeDatedFolder in the current operation are removed.
    std::error_code ignored;
    if (PlainDirectory(folder)) fs::remove_all(folder, ignored);
}

} // namespace

extern "C" const char* aln_begin_savedata_session(const char* user_dir) {
    std::error_code ec;
    const fs::path root = ProfileRoot(PathFromUtf8(user_dir), ec);
    if (ec || root.empty()) return kProfileUnavailable;
    static SaveLock lock;
    if (const char* error = lock.Acquire(root, false)) return error;
    const auto previous = Status(root / kRollback, ec);
    if (ec) return kSaveLocationError;
    if (!fs::exists(previous)) return nullptr;
    const auto live = Status(root / kSaveData, ec);
    if (ec) return kSaveLocationError;
    if (fs::exists(live)) return nullptr;
    lock.Close();
    if (const char* error = lock.Acquire(root, true)) return error;
    return RecoverIfMissing(root, ec) ? nullptr : "The interrupted save restore could not be recovered.";
}

ProfileToolResult BackUpSaves(const fs::path& user) {
    std::error_code ec;
    const fs::path root = ProfileRoot(user, ec);
    if (ec || root.empty()) return {{}, kProfileUnavailable};
    SaveLock lock;
    if (const char* error = lock.Acquire(root, true)) return {{}, error};
    if (!RecoverIfMissing(root, ec)) return {{}, kSaveLocationError};
    const auto folder = MakeDatedFolder(root / kSaveBackupsFolder, "", ec);
    if (folder.empty()) return {{}, kSaveLocationError};
    if (!CopySaves(root / kSaveData, folder / kSaveData) ||
        !WriteText(folder / kBackupMarker, kBackupFormat)) {
        RemoveStaging(folder);
        return {{}, "No complete backup could be made. Check that the profile has saves and enough disk space."};
    }
    return {folder, {}};
}

ProfileToolResult RestoreSaves(const fs::path& user, const fs::path& backup) {
    if (!IsBackup(backup)) return {{}, "Select a backup created by Tearaway Native."};
    std::error_code ec;
    const fs::path root = ProfileRoot(user, ec);
    if (ec || root.empty()) return {{}, kProfileUnavailable};
    SaveLock lock;
    if (const char* error = lock.Acquire(root, true)) return {{}, error};
    if (!RecoverIfMissing(root, ec)) return {{}, kSaveLocationError};
    const fs::path live = root / kSaveData, previous = root / kRollback;
    const bool replacing = fs::exists(Status(live, ec));
    if (ec || (replacing && !PlainDirectory(live))) return {{}, kSaveLocationError};
    if (fs::exists(Status(previous, ec)) && (!PlainDirectory(previous) || ArchivePrevious(root, ec).empty())) {
        return {{}, "The saves from the previous restore are still in .savedata-rollback."};
    }
    if (ec) return {{}, kSaveLocationError};
    const auto staging = MakeDatedFolder(root / kSaveBackupsFolder, ".restoring-", ec);
    if (staging.empty()) return {{}, kSaveLocationError};
    if (!CopySaves(backup / kSaveData, staging / kSaveData)) {
        RemoveStaging(staging);
        return {{}, "The selected backup could not be copied in full."};
    }
    if (replacing) fs::rename(live, previous, ec);
    if (!ec) fs::rename(staging / kSaveData, live, ec);
    RemoveStaging(staging);
    if (ec) {
        std::error_code recovery;
        if (!RecoverIfMissing(root, recovery)) {
            return {{}, "Restore interrupted. The previous saves are in .savedata-rollback."};
        }
        return {{}, "The backup could not be restored. Your previous saves are available."};
    }
    if (!replacing) return {live, {}};
    const auto archived = ArchivePrevious(root, ec);
    return {archived.empty() ? previous : archived, {}};
}

ProfileToolResult ExportDiagnostics(const fs::path& user, const fs::path& logs, const fs::path& running_log,
                                    const ReportFacts& facts, const std::vector<fs::path>& private_paths) {
    auto found = FindGameLogs(logs, running_log);
    if (found.empty()) return {{}, "No session log is available to export."};
    GameLog& selected = found[DefaultGameLog(found)];
    selected.name = "Session log";
    const auto package = BuildIncidentPackage("Tearaway Native local diagnostics", selected, facts,
                                              GatherPrivateFacts(private_paths, user));
    if (!package) return {{}, "The session log could not be read."};
    std::error_code ec;
    const fs::path root = ProfileRoot(user, ec);
    if (ec || root.empty()) return {{}, kProfileUnavailable};
    const auto folder = MakeDatedFolder(root / "diagnostics", "", ec);
    if (folder.empty()) return {{}, "The diagnostics folder could not be created."};
    const fs::path report = folder / "TearawayNative-diagnostics.txt";
    if (!WriteText(report, IncidentPreviewText(*package))) {
        RemoveStaging(folder);
        return {{}, "The diagnostics report could not be written."};
    }
    return {report, {}};
}

} // namespace aln

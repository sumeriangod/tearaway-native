#include "dlss_install.h"

#include <windows.h>
#include <objbase.h>
#include <softpub.h>
#include <wintrust.h>

#include <string_view>
#include <system_error>

#include "trg/download.h"
#include "trg/platform.h"
#include "updater/sha256.h"
#include "utf8.h"

namespace aln {
namespace {

namespace fs = std::filesystem;

constexpr char kRuntimeUrl[] =
    "https://raw.githubusercontent.com/NVIDIA/DLSS/v310.9.16/lib/Windows_x86_64/rel/nvngx_dlss.dll";
constexpr char kRuntimeSha256[] = "d00b5b0ab29c3ca101b70c3a5ecb3a01b7ef33766a3383a28a18623083e6123e";
constexpr long long kRuntimeBytes = 58'956'912;
constexpr std::wstring_view kPublisher = L"NVIDIA Corporation";
constexpr char kCancelled[] = "DLSS installation cancelled.";
constexpr char kAlreadyPresent[] = "nvngx_dlss.dll is already in the game folder.";

struct DlssStaging {
    fs::path directory;
    fs::path runtime = directory / kDlssRuntimeName;
    fs::path partial = runtime.wstring() + L".part";

    ~DlssStaging() {
        std::error_code ec;
        fs::remove(partial, ec);
        fs::remove(runtime, ec);
        fs::remove(directory, ec);
    }
};

bool SignedByNvidia(const fs::path& path) {
    WINTRUST_FILE_INFO file{};
    file.cbStruct = sizeof(file);
    file.pcwszFilePath = path.c_str();

    WINTRUST_DATA data{};
    data.cbStruct = sizeof(data);
    data.dwUIChoice = WTD_UI_NONE;
    data.fdwRevocationChecks = WTD_REVOKE_NONE;
    data.dwUnionChoice = WTD_CHOICE_FILE;
    data.pFile = &file;
    data.dwStateAction = WTD_STATEACTION_VERIFY;

    GUID action = WINTRUST_ACTION_GENERIC_VERIFY_V2;
    bool signed_by_nvidia = false;
    if (WinVerifyTrust(nullptr, &action, &data) == ERROR_SUCCESS) {
        if (auto* provider = WTHelperProvDataFromStateData(data.hWVTStateData)) {
            const auto* signer = WTHelperGetProvSignerFromChain(provider, 0, FALSE, 0);
            if (signer && signer->csCertChain > 0 && signer->pasCertChain[0].pCert) {
                wchar_t name[64]{};
                const DWORD length = CertGetNameStringW(signer->pasCertChain[0].pCert, CERT_NAME_SIMPLE_DISPLAY_TYPE,
                                                       0, nullptr, name, 64);
                signed_by_nvidia = length == kPublisher.size() + 1 &&
                                   std::wstring_view(name, length - 1) == kPublisher;
            }
        }
    }
    data.dwStateAction = WTD_STATEACTION_CLOSE;
    WinVerifyTrust(nullptr, &action, &data);
    return signed_by_nvidia;
}

} // namespace

std::string InstallDlssRuntime(const fs::path& directory, trg::Task& task) {
    if (task.cancelled()) return kCancelled;
    if (directory.empty()) return "Could not find the game executable folder.";

    const fs::path destination = directory / kDlssRuntimeName;
    std::error_code ec;
    if (fs::exists(destination, ec)) return kAlreadyPresent;

    GUID id{};
    wchar_t suffix[39]{};
    if (FAILED(CoCreateGuid(&id)) || StringFromGUID2(id, suffix, 39) == 0) {
        return "Could not prepare the DLSS download.";
    }
    const fs::path staging_dir = directory / (std::wstring(L".tearaway-dlss-") + suffix);
    if (!fs::create_directory(staging_dir, ec)) {
        return "Could not create a temporary folder next to tearaway.exe. Check that the game folder is writable.";
    }
    const DlssStaging staging{staging_dir};

    trg::HttpOptions options;
    options.max_bytes = kRuntimeBytes;
    options.progress_total = kRuntimeBytes;
    options.max_redirects = 0;
    options.total_timeout_ms = 600'000;
    const std::string download_error = trg::DownloadFile(task, kRuntimeUrl, Utf8(staging.runtime), options);
    if (!download_error.empty()) return "DLSS download failed. " + download_error;
    if (task.cancelled()) return kCancelled;

    task.SetLabel("Verifying DLSS...");
    task.Progress(0, 0);
    std::string hash_error;
    if (fs::file_size(staging.runtime, ec) != kRuntimeBytes || ec ||
        trg::update::Sha256FileHex(staging.runtime, hash_error) != kRuntimeSha256) {
        return "The DLSS download failed the integrity check. Try again.";
    }
    if (task.cancelled()) return kCancelled;
    if (!SignedByNvidia(staging.runtime)) return "Could not verify the NVIDIA signature on the DLSS download.";
    if (task.cancelled()) return kCancelled;

    // Same volume, and an existing runtime wins even if it appeared during the download.
    if (!MoveFileExW(staging.runtime.c_str(), destination.c_str(), MOVEFILE_WRITE_THROUGH)) {
        return fs::exists(destination, ec) ? kAlreadyPresent : "Could not install nvngx_dlss.dll next to tearaway.exe.";
    }
    return {};
}

} // namespace aln

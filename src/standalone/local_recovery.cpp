#include "standalone/local_recovery.h"

#include <shlobj.h>

#include <string>

namespace taskbar_group::standalone {
namespace {

std::wstring RecoveryIniPath() {
    PWSTR raw_local = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &raw_local)) || !raw_local) {
        return {};
    }
    std::wstring base = std::wstring(raw_local) + L"\\TaskbarGroupExtension";
    CoTaskMemFree(raw_local);
    CreateDirectoryW(base.c_str(), nullptr);
    const std::wstring rec_dir = base + L"\\recovery";
    CreateDirectoryW(rec_dir.c_str(), nullptr);
    return rec_dir + L"\\session-state.ini";
}

}  // namespace

std::size_t ReadRecoveryStorageString(PCWSTR key, PWSTR buffer, std::size_t buffer_chars) {
    if (!key || !buffer || buffer_chars == 0) {
        return 0;
    }
    buffer[0] = L'\0';
    const std::wstring path = RecoveryIniPath();
    if (path.empty()) {
        return 0;
    }
    return static_cast<std::size_t>(
        GetPrivateProfileStringW(L"LocalStorage", key, L"", buffer, static_cast<DWORD>(buffer_chars), path.c_str()));
}

bool WriteRecoveryStorageString(PCWSTR key, PCWSTR value) {
    if (!key || !value) {
        return false;
    }
    const std::wstring path = RecoveryIniPath();
    if (path.empty()) {
        return false;
    }
    return WritePrivateProfileStringW(L"LocalStorage", key, value, path.c_str()) != FALSE;
}

}  // namespace taskbar_group::standalone

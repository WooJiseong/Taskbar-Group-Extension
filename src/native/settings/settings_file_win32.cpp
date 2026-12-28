#include "settings/settings_mutator.h"
#include "settings/settings_snapshot.h"

#include <windows.h>
#include <objbase.h>
#include <shlobj.h>

#include <cstdio>
#include <memory>

namespace taskbar_group {
namespace {

std::optional<std::wstring> ResolveUserBaseDirectory() {
    PWSTR raw_directory = nullptr;
    const auto result = SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &raw_directory);
    const std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> directory(raw_directory, CoTaskMemFree);
    if (FAILED(result) || !directory) {
        return std::nullopt;
    }
    std::wstring path = directory.get();
    path += L"\\TaskbarGroupExtension";
    return path;
}

std::optional<SettingsSnapshot> ReadSettingsAtPath(const std::wstring& path) {
    const auto handle = CreateFileW(path.c_str(), GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        return std::nullopt;
    }
    const std::unique_ptr<void, decltype(&CloseHandle)> file(handle, CloseHandle);
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file.get(), &size) || size.QuadPart <= 0 ||
        size.QuadPart > static_cast<LONGLONG>(max_settings_bytes)) {
        return std::nullopt;
    }
    std::string bytes(static_cast<std::size_t>(size.QuadPart), '\0');
    DWORD count = 0;
    if (!ReadFile(file.get(), bytes.data(), static_cast<DWORD>(size.QuadPart), &count, nullptr) ||
        count != size.QuadPart) {
        return std::nullopt;
    }
    char extra = 0;
    if (!ReadFile(file.get(), &extra, 1, &count, nullptr) || count != 0) {
        return std::nullopt;
    }
    return ParseSettings(bytes);
}

bool EnsureDirectory(const std::wstring& path) {
    if (CreateDirectoryW(path.c_str(), nullptr)) {
        return true;
    }
    return GetLastError() == ERROR_ALREADY_EXISTS;
}

std::wstring AsciiToWide(std::string_view ascii) {
    std::wstring out;
    out.reserve(ascii.size());
    for (char ch : ascii) {
        out.push_back(static_cast<wchar_t>(static_cast<unsigned char>(ch)));
    }
    return out;
}

}  // namespace

std::optional<SettingsSnapshot> ReadCurrentUserSettings() {
    const auto base = ResolveUserBaseDirectory();
    if (!base) {
        return std::nullopt;
    }
    return ReadSettingsAtPath(*base + L"\\settings\\settings.json");
}

std::optional<std::string> GenerateSettingsId() {
    GUID guid{};
    if (FAILED(CoCreateGuid(&guid))) {
        return std::nullopt;
    }
    char buffer[33]{};
    const int written = std::snprintf(buffer, sizeof(buffer),
        "%08lx%04x%04x%02x%02x%02x%02x%02x%02x%02x%02x",
        static_cast<unsigned long>(guid.Data1), guid.Data2, guid.Data3,
        guid.Data4[0], guid.Data4[1], guid.Data4[2], guid.Data4[3],
        guid.Data4[4], guid.Data4[5], guid.Data4[6], guid.Data4[7]);
    if (written != 32) {
        return std::nullopt;
    }
    return std::string(buffer, 32);
}

std::optional<SettingsSnapshot> WriteCurrentUserSettings(
    const SettingsSnapshot& updated, std::string_view expected_revision) {
    const auto base = ResolveUserBaseDirectory();
    if (!base) {
        return std::nullopt;
    }
    const auto settings_dir = *base + L"\\settings";
    const auto recovery_dir = *base + L"\\recovery";
    if (!EnsureDirectory(*base) || !EnsureDirectory(settings_dir) || !EnsureDirectory(recovery_dir)) {
        return std::nullopt;
    }

    const auto lock_path = settings_dir + L"\\write.lock";
    const auto lock_handle = CreateFileW(lock_path.c_str(), GENERIC_READ | GENERIC_WRITE,
        0, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (lock_handle == INVALID_HANDLE_VALUE) {
        return std::nullopt;
    }
    const std::unique_ptr<void, decltype(&CloseHandle)> writer_lock(lock_handle, CloseHandle);

    const auto current_path = settings_dir + L"\\settings.json";
    const auto backup_path = recovery_dir + L"\\last-known-good.json";
    const DWORD attrs = GetFileAttributesW(current_path.c_str());
    const bool exists = attrs != INVALID_HANDLE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0;
    if (exists) {
        const auto current = ReadSettingsAtPath(current_path);
        if (!current || current->revision != expected_revision) {
            return std::nullopt;
        }
    } else if (!expected_revision.empty() && expected_revision != std::string(32, '0')) {
        return std::nullopt;
    }

    const auto next_revision = GenerateSettingsId();
    if (!next_revision) {
        return std::nullopt;
    }
    SettingsSnapshot next = updated;
    next.revision = *next_revision;
    const auto serialized = SerializeSettings(next);
    if (!serialized) {
        return std::nullopt;
    }

    const auto temp_path = settings_dir + L"\\." + AsciiToWide(next.revision) + L".tmp";
    bool temp_created = false;
    {
        const auto temp_handle = CreateFileW(temp_path.c_str(), GENERIC_WRITE, 0, nullptr,
            CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (temp_handle == INVALID_HANDLE_VALUE) {
            return std::nullopt;
        }
        temp_created = true;
        const std::unique_ptr<void, decltype(&CloseHandle)> temp_file(temp_handle, CloseHandle);
        DWORD written = 0;
        if (!WriteFile(temp_file.get(), serialized->data(), static_cast<DWORD>(serialized->size()), &written, nullptr) ||
            written != serialized->size() || !FlushFileBuffers(temp_file.get())) {
            DeleteFileW(temp_path.c_str());
            return std::nullopt;
        }
    }

    BOOL installed = FALSE;
    if (exists) {
        installed = ReplaceFileW(current_path.c_str(), temp_path.c_str(), backup_path.c_str(),
            REPLACEFILE_IGNORE_MERGE_ERRORS, nullptr, nullptr);
    } else {
        installed = MoveFileExW(temp_path.c_str(), current_path.c_str(),
            MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    }
    if (!installed) {
        if (temp_created) {
            DeleteFileW(temp_path.c_str());
        }
        return std::nullopt;
    }
    return next;
}

}  // namespace taskbar_group

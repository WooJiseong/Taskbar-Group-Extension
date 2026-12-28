#include "adapter/explorer_build.h"

#include <windows.h>
#include <tlhelp32.h>

#include <algorithm>
#include <memory>
#include <string>

namespace taskbar_group {
namespace {

using Handle = std::unique_ptr<void, decltype(&CloseHandle)>;
constexpr std::array module_names{
    L"explorer.exe", L"taskbar.dll", L"Taskbar.View.dll", L"Microsoft.UI.Xaml.dll",
};
static_assert(module_names.size() == ExplorerBuild{}.images.size());
constexpr std::size_t taskbar_xaml_index = module_names.size() - 1;
constexpr auto taskbar_xaml_relative_path =
    L"\\SystemApps\\Microsoft.UI.Xaml.CBS_8wekyb3d8bbwe\\Microsoft.UI.Xaml.dll";

template<class Header>
bool ReadImageHeader(HANDLE process, const MODULEENTRY32W& module, std::size_t offset, Header& header) {
    if (offset > module.modBaseSize || sizeof(header) > module.modBaseSize - offset) {
        return false;
    }
    SIZE_T bytes{};
    const auto address = reinterpret_cast<std::uintptr_t>(module.modBaseAddr) + offset;
    return ReadProcessMemory(process, reinterpret_cast<const void*>(address), &header, sizeof(header), &bytes) &&
        bytes == sizeof(header);
}

std::optional<MappedImage> InspectImage(HANDLE process, const MODULEENTRY32W& module) {
    IMAGE_DOS_HEADER dos{};
    IMAGE_NT_HEADERS64 nt{};
    if (!ReadImageHeader(process, module, 0, dos) || dos.e_magic != IMAGE_DOS_SIGNATURE ||
        dos.e_lfanew < static_cast<LONG>(sizeof(dos)) ||
        !ReadImageHeader(process, module, static_cast<std::size_t>(dos.e_lfanew), nt) ||
        nt.Signature != IMAGE_NT_SIGNATURE || nt.FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 ||
        nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
        nt.OptionalHeader.SizeOfImage != module.modBaseSize) {
        return std::nullopt;
    }
    return MappedImage{nt.FileHeader.TimeDateStamp, nt.OptionalHeader.SizeOfImage};
}

bool ReadBuild(ExplorerBuild& result) {
    constexpr auto key = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";
    std::array<wchar_t, 7> build{};
    DWORD bytes = sizeof(build);
    DWORD revision{};
    DWORD revision_bytes = sizeof(revision);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, key, L"CurrentBuildNumber", RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY,
            nullptr, build.data(), &bytes) != ERROR_SUCCESS ||
        RegGetValueW(HKEY_LOCAL_MACHINE, key, L"UBR", RRF_RT_REG_DWORD | RRF_SUBKEY_WOW6464KEY,
            nullptr, &revision, &revision_bytes) != ERROR_SUCCESS) {
        return false;
    }
    for (wchar_t digit : build) {
        if (digit == L'\0') {
            break;
        }
        if (digit < L'0' || digit > L'9') {
            return false;
        }
        result.build = result.build * 10 + static_cast<std::uint32_t>(digit - L'0');
    }
    result.revision = revision;
    return result.build != 0;
}

}  // namespace

std::optional<ExplorerBuild> InspectExplorerBuild() {
    const auto desktop = GetShellWindow();
    DWORD process_id{};
    DWORD shell_session{};
    DWORD current_session{};
    if (!desktop || !GetWindowThreadProcessId(desktop, &process_id) ||
        !ProcessIdToSessionId(process_id, &shell_session) ||
        !ProcessIdToSessionId(GetCurrentProcessId(), &current_session) ||
        shell_session != current_session) {
        return std::nullopt;
    }
    const Handle process(OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process_id), CloseHandle);
    if (!process) {
        return std::nullopt;
    }
    std::array<wchar_t, MAX_PATH> windows_directory{};
    const auto windows_path_length = GetSystemWindowsDirectoryW(
        windows_directory.data(), static_cast<UINT>(windows_directory.size()));
    if (windows_path_length == 0 || windows_path_length >= windows_directory.size()) {
        return std::nullopt;
    }
    std::wstring taskbar_xaml_path(windows_directory.data(), windows_path_length);
    taskbar_xaml_path += taskbar_xaml_relative_path;

    HANDLE raw_modules = INVALID_HANDLE_VALUE;
    for (int attempt = 0; attempt < 5; ++attempt) {
        raw_modules = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, process_id);
        if (raw_modules != INVALID_HANDLE_VALUE || GetLastError() != ERROR_BAD_LENGTH) {
            break;
        }
        Sleep(10);
    }
    if (raw_modules == INVALID_HANDLE_VALUE) {
        return std::nullopt;
    }
    const Handle modules(raw_modules, CloseHandle);
    ExplorerBuild result;
    MODULEENTRY32W module{};
    module.dwSize = sizeof(module);
    if (!ReadBuild(result) || !Module32FirstW(modules.get(), &module) ||
        CompareStringOrdinal(module.szModule, -1, module_names.front(), -1, TRUE) != CSTR_EQUAL) {
        return std::nullopt;
    }
    std::array<bool, module_names.size()> found{};
    do {
        for (std::size_t index = 0; index < module_names.size(); ++index) {
            if (CompareStringOrdinal(module.szModule, -1, module_names[index], -1, TRUE) != CSTR_EQUAL) {
                continue;
            }
            // Explorer can also load WinUI 3 for its file browsing UI. Only
            // the WinUI package used by this taskbar counts toward the guard.
            if (index == taskbar_xaml_index &&
                CompareStringOrdinal(module.szExePath, -1, taskbar_xaml_path.c_str(), -1, TRUE) != CSTR_EQUAL) {
                break;
            }
            const auto image = InspectImage(process.get(), module);
            if (found[index] || !image) {
                return std::nullopt;
            }
            found[index] = true;
            result.images[index] = *image;
            break;
        }
    } while (Module32NextW(modules.get(), &module));
    if (GetLastError() != ERROR_NO_MORE_FILES ||
        !std::ranges::all_of(found, [](bool present) { return present; })) {
        return std::nullopt;
    }
    return result;
}

bool MatchesCurrentExplorerProcessTarget() {
    ExplorerBuild version;
    if (!ReadBuild(version)) {
        return false;
    }
    const auto raw_modules = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
    if (raw_modules == INVALID_HANDLE_VALUE) {
        return false;
    }
    const Handle modules(raw_modules, CloseHandle);
    MODULEENTRY32W module{};
    module.dwSize = sizeof(module);
    if (!Module32FirstW(modules.get(), &module) ||
        CompareStringOrdinal(module.szModule, -1, module_names.front(), -1, TRUE) != CSTR_EQUAL) {
        return false;
    }
    const auto image = InspectImage(GetCurrentProcess(), module);
    return image && MatchesExplorerProcessTarget(version.build, version.revision, *image);
}

}  // namespace taskbar_group

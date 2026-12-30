// TaskbarGroupSetup.exe — Non-admin per-user installer & uninstaller for Taskbar Group Extension (Gate 3).
// - Zero UAC / zero administrator privileges required.
// - Installs to %LOCALAPPDATA%\Programs\TaskbarGroupExtension\.
// - Extracts embedded allowlisted ZIP payload appended to the executable (self-extracting trailer).
// - Creates Start Menu shortcuts & HKCU Uninstall entry (Windows Settings -> Apps -> Installed apps).
// - Preserves existing %LOCALAPPDATA%\TaskbarGroupExtension\settings\settings.json on upgrade/uninstall
//   (optional --purge-data removes user data explicitly).
// - Supports both interactive GUI dialogs and silent CLI flags (--install --silent, --uninstall --silent).

#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;

constexpr PCWSTR kAppName = L"Taskbar Group Extension";
#define TGX_WIDEN_IMPL(x) L##x
#define TGX_WIDEN(x) TGX_WIDEN_IMPL(x)
#define TGX_STRINGIFY_IMPL(x) #x
#define TGX_STRINGIFY(x) TGX_STRINGIFY_IMPL(x)
#ifdef TGX_APP_VERSION_RAW
constexpr PCWSTR kAppVersion = TGX_WIDEN(TGX_STRINGIFY(TGX_APP_VERSION_RAW));
#else
constexpr PCWSTR kAppVersion = L"0.46.0-beta";
#endif
constexpr PCWSTR kPublisher = L"Taskbar Group Extension Contributors";
constexpr PCWSTR kUninstallKeyPath = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\TaskbarGroupExtension";
constexpr char kPayloadMagic[16] = {'T','G','X','P','A','Y','L','O','A','D','V','1','\0','\0','\0','\0'};

struct PayloadTrailer {
    char magic[16];
    std::uint64_t payload_offset;
    std::uint64_t payload_size;
};

std::wstring GetLocalAppData() {
    PWSTR raw = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &raw)) || !raw) {
        return {};
    }
    std::wstring path(raw);
    CoTaskMemFree(raw);
    return path;
}

std::wstring GetStartMenuProgramsDir() {
    PWSTR raw = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_Programs, 0, nullptr, &raw)) || !raw) {
        return {};
    }
    std::wstring path(raw);
    CoTaskMemFree(raw);
    return path;
}

std::wstring GetSelfExePath() {
    wchar_t buf[MAX_PATH]{};
    const DWORD len = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
    return std::wstring(buf, len);
}

bool RunProcessWait(const std::wstring& cmd_line, DWORD timeout_ms = 60000) {
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    std::wstring mutable_cmd = cmd_line;
    if (!CreateProcessW(nullptr, mutable_cmd.data(), nullptr, nullptr, FALSE,
            CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        return false;
    }
    const DWORD waited = WaitForSingleObject(pi.hProcess, timeout_ms);
    DWORD exit_code = 1;
    GetExitCodeProcess(pi.hProcess, &exit_code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return waited == WAIT_OBJECT_0 && exit_code == 0;
}

bool LaunchDetached(const std::wstring& exe_path, const std::wstring& args = L"") {
    std::wstring cmd = L"\"" + exe_path + L"\"";
    if (!args.empty()) {
        cmd += L" " + args;
    }
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW | STARTF_USESTDHANDLES;
    si.wShowWindow = SW_HIDE;
    si.hStdInput = nullptr;
    si.hStdOutput = nullptr;
    si.hStdError = nullptr;
    PROCESS_INFORMATION pi{};
    const DWORD base_flags = CREATE_NO_WINDOW | DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP;
    const std::wstring work_dir = fs::path(exe_path).parent_path().wstring();
    std::wstring cmd_try = cmd;
    BOOL ok = CreateProcessW(exe_path.c_str(), cmd_try.data(), nullptr, nullptr, FALSE,
        base_flags | CREATE_BREAKAWAY_FROM_JOB, nullptr, work_dir.empty() ? nullptr : work_dir.c_str(), &si, &pi);
    if (!ok) {
        cmd_try = cmd;
        ok = CreateProcessW(exe_path.c_str(), cmd_try.data(), nullptr, nullptr, FALSE,
            base_flags, nullptr, work_dir.empty() ? nullptr : work_dir.c_str(), &si, &pi);
    }
    if (!ok) {
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

bool CreateShortcut(const std::wstring& link_path, const std::wstring& target_path,
                    const std::wstring& args, const std::wstring& work_dir, const std::wstring& desc) {
    IShellLinkW* link = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
            IID_IShellLinkW, reinterpret_cast<void**>(&link))) || !link) {
        return false;
    }
    link->SetPath(target_path.c_str());
    if (!args.empty()) link->SetArguments(args.c_str());
    if (!work_dir.empty()) link->SetWorkingDirectory(work_dir.c_str());
    if (!desc.empty()) link->SetDescription(desc.c_str());

    IPersistFile* pf = nullptr;
    bool ok = false;
    if (SUCCEEDED(link->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&pf))) && pf) {
        ok = SUCCEEDED(pf->Save(link_path.c_str(), TRUE));
        pf->Release();
    }
    link->Release();
    return ok;
}

bool ExtractEmbeddedZip(const std::wstring& self_exe, const std::wstring& temp_zip_path,
                        std::uint64_t* out_stub_size = nullptr) {
    std::ifstream in(fs::path(self_exe), std::ios::binary | std::ios::ate);
    if (!in) return false;
    const auto file_size = static_cast<std::uint64_t>(in.tellg());
    if (file_size <= sizeof(PayloadTrailer)) return false;

    in.seekg(static_cast<std::streamoff>(file_size - sizeof(PayloadTrailer)));
    PayloadTrailer trailer{};
    in.read(reinterpret_cast<char*>(&trailer), sizeof(trailer));
    if (!in || std::memcmp(trailer.magic, kPayloadMagic, sizeof(kPayloadMagic)) != 0) {
        return false;
    }
    if (trailer.payload_size == 0 || trailer.payload_offset + trailer.payload_size + sizeof(PayloadTrailer) != file_size) {
        return false;
    }
    if (out_stub_size) {
        *out_stub_size = trailer.payload_offset;
    }

    in.seekg(static_cast<std::streamoff>(trailer.payload_offset));
    std::ofstream out(fs::path(temp_zip_path), std::ios::binary | std::ios::trunc);
    if (!out) return false;
    std::vector<char> buf(65536);
    std::uint64_t rem = trailer.payload_size;
    while (rem > 0) {
        const std::size_t chunk = static_cast<std::size_t>(std::min<std::uint64_t>(rem, buf.size()));
        in.read(buf.data(), static_cast<std::streamsize>(chunk));
        if (!in) return false;
        out.write(buf.data(), static_cast<std::streamsize>(chunk));
        if (!out) return false;
        rem -= chunk;
    }
    return true;
}

bool WriteSlimUninstaller(const std::wstring& self_exe, const std::wstring& uninstaller_exe, std::uint64_t stub_size) {
    if (stub_size == 0) {
        return CopyFileW(self_exe.c_str(), uninstaller_exe.c_str(), FALSE) != FALSE;
    }
    std::ifstream in(fs::path(self_exe), std::ios::binary);
    std::ofstream out(fs::path(uninstaller_exe), std::ios::binary | std::ios::trunc);
    if (!in || !out) return false;
    std::vector<char> buf(65536);
    std::uint64_t rem = stub_size;
    while (rem > 0) {
        const std::size_t chunk = static_cast<std::size_t>(std::min<std::uint64_t>(rem, buf.size()));
        in.read(buf.data(), static_cast<std::streamsize>(chunk));
        if (!in) return false;
        out.write(buf.data(), static_cast<std::streamsize>(chunk));
        if (!out) return false;
        rem -= chunk;
    }
    return true;
}

void RegisterUninstallEntry(const std::wstring& install_dir, const std::wstring& uninstaller_exe) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kUninstallKeyPath, 0, nullptr, 0,
            KEY_WRITE, nullptr, &key, nullptr) != ERROR_SUCCESS) {
        return;
    }
    const auto set_sz = [&](PCWSTR name, const std::wstring& val) {
        RegSetValueExW(key, name, 0, REG_SZ,
            reinterpret_cast<const BYTE*>(val.c_str()),
            static_cast<DWORD>((val.size() + 1) * sizeof(wchar_t)));
    };
    const auto set_dw = [&](PCWSTR name, DWORD val) {
        RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&val), sizeof(val));
    };
    set_sz(L"DisplayName", kAppName);
    set_sz(L"DisplayVersion", kAppVersion);
    set_sz(L"Publisher", kPublisher);
    set_sz(L"InstallLocation", install_dir);
    set_sz(L"DisplayIcon", install_dir + L"\\TaskbarGroup.Manager.exe");
    set_sz(L"UninstallString", L"\"" + uninstaller_exe + L"\" --uninstall");
    set_sz(L"QuietUninstallString", L"\"" + uninstaller_exe + L"\" --uninstall --silent");
    set_dw(L"NoModify", 1);
    set_dw(L"NoRepair", 1);
    RegCloseKey(key);
}

void EnsureInitialSettingsEnabled(const std::wstring& local_app_data) {
    const fs::path settings_dir = fs::path(local_app_data) / L"TaskbarGroupExtension" / L"settings";
    const fs::path settings_file = settings_dir / L"settings.json";
    std::error_code ec;
    fs::create_directories(settings_dir, ec);
    if (!fs::exists(settings_file, ec)) {
        // Clean 0-group starter configuration (existing user settings are NEVER overwritten!).
        const char* starter =
            "{\n"
            "  \"schemaVersion\": 1,\n"
            "  \"revision\": \"00000000000000000000000000000001\",\n"
            "  \"enabled\": true,\n"
            "  \"interaction\": {\n"
            "    \"clickMode\": \"timed\",\n"
            "    \"hoverOpenMs\": 200,\n"
            "    \"hoverCloseMs\": 350,\n"
            "    \"timedLockMs\": 5000,\n"
            "    \"animationMs\": 150\n"
            "  },\n"
            "  \"labs\": {\n"
            "    \"nestedGroups\": false,\n"
            "    \"groupOverrides\": false\n"
            "  },\n"
            "  \"apps\": [],\n"
            "  \"groups\": [],\n"
            "  \"rootOrder\": []\n"
            "}\n";
        std::ofstream out(settings_file, std::ios::binary | std::ios::trunc);
        out.write(starter, static_cast<std::streamsize>(std::strlen(starter)));
    }
}

int DoInstall(bool silent, bool no_launch, bool no_autostart) {
    const std::wstring local = GetLocalAppData();
    const std::wstring programs = GetStartMenuProgramsDir();
    if (local.empty()) {
        if (!silent) MessageBoxW(nullptr, L"LOCALAPPDATA 경로를 확인할 수 없습니다.", kAppName, MB_ICONERROR);
        return 1;
    }

    const std::wstring install_dir = local + L"\\Programs\\TaskbarGroupExtension";
    const std::wstring host_exe = install_dir + L"\\TaskbarGroupHost.exe";
    const std::wstring mgr_exe = install_dir + L"\\TaskbarGroup.Manager.exe";
    const std::wstring uninstaller_exe = install_dir + L"\\Uninstall.exe";

    if (!silent) {
        const std::wstring msg =
            L"Taskbar Group Extension (" + std::wstring(kAppVersion) + L")을 설치할까요?\n\n"
            L"• 설치 위치 (관리자 권한 불필요):\n  " + install_dir + L"\n"
            L"• 사용자 설정 위치:\n  %LOCALAPPDATA%\\TaskbarGroupExtension\\\n"
            L"• Windows 기본 작업 표시줄 고정(pin)을 수정하지 않으며, 언제든 원클릭으로 원복/제거할 수 있습니다.";
        if (MessageBoxW(nullptr, msg.c_str(), kAppName, MB_OKCANCEL | MB_ICONINFORMATION) != IDOK) {
            return 0;
        }
    }

    // Stop any prior installed version cleanly before replacing binaries.
    if (fs::exists(host_exe)) {
        RunProcessWait(L"\"" + host_exe + L"\" --stop", 10000);
        Sleep(400);
    }

    std::error_code ec;
    fs::create_directories(install_dir, ec);

    const std::wstring self_exe = GetSelfExePath();
    const std::wstring temp_zip = install_dir + L"\\.payload.zip";
    std::uint64_t stub_size = 0;
    if (!ExtractEmbeddedZip(self_exe, temp_zip, &stub_size)) {
        if (!silent) MessageBoxW(nullptr, L"설치 패키지 페이로드를 추출할 수 없습니다.", kAppName, MB_ICONERROR);
        return 2;
    }

    // Extract allowlisted ZIP payload via built-in Windows tar.exe (bsdtar supports ZIP natively on Windows 10/11).
    const std::wstring extract_cmd = L"tar.exe -xf \"" + temp_zip + L"\" -C \"" + install_dir + L"\"";
    const bool extracted = RunProcessWait(extract_cmd, 120000);
    fs::remove(temp_zip, ec);
    if (!extracted || !fs::exists(host_exe)) {
        if (!silent) MessageBoxW(nullptr, L"설치 파일 압축 해제에 실패했습니다.", kAppName, MB_ICONERROR);
        return 3;
    }

    // Write slim native PE stub (~2 MB, without appended ZIP payload) as Uninstall.exe.
    WriteSlimUninstaller(self_exe, uninstaller_exe, stub_size);

    EnsureInitialSettingsEnabled(local);

    if (!no_autostart) {
        RunProcessWait(L"\"" + host_exe + L"\" --install-autostart", 5000);
    }

    // Create Start Menu shortcuts
    if (!programs.empty()) {
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        const std::wstring sm_dir = programs + L"\\Taskbar Group Extension";
        fs::create_directories(sm_dir, ec);
        CreateShortcut(sm_dir + L"\\Taskbar Group Extension 시작.lnk", host_exe, L"", install_dir, L"Start Taskbar Group Extension");
        CreateShortcut(sm_dir + L"\\Taskbar Group Extension 중지.lnk", host_exe, L"--stop", install_dir, L"Stop Taskbar Group Extension");
        if (fs::exists(mgr_exe)) {
            CreateShortcut(sm_dir + L"\\Taskbar Group Extension 설정.lnk", mgr_exe, L"", install_dir, L"Configure Taskbar Group Extension");
        }
        CreateShortcut(sm_dir + L"\\Taskbar Group Extension 제거.lnk", uninstaller_exe, L"--uninstall", install_dir, L"Uninstall Taskbar Group Extension");
        CoUninitialize();
    }

    RegisterUninstallEntry(install_dir, uninstaller_exe);

    if (!no_launch) {
        LaunchDetached(host_exe);
    }

    if (!silent) {
        MessageBoxW(nullptr,
            L"설치가 완료되었습니다!\n\n"
            L"• 작업 표시줄에서 앱을 다른 앱 위에 0.4초 겹쳐 드롭하면 첫 그룹이 생성됩니다.\n"
            L"• 제거는 [Windows 설정 → 앱 → 설치된 앱]에서 언제든 원클릭으로 원복할 수 있습니다.",
            kAppName, MB_OK | MB_ICONINFORMATION);
    }
    return 0;
}

int DoUninstall(bool silent, bool purge_data) {
    const std::wstring local = GetLocalAppData();
    const std::wstring programs = GetStartMenuProgramsDir();
    if (local.empty()) return 1;

    const std::wstring install_dir = local + L"\\Programs\\TaskbarGroupExtension";
    const std::wstring host_exe = install_dir + L"\\TaskbarGroupHost.exe";

    if (!silent) {
        const int ans = MessageBoxW(nullptr,
            L"Taskbar Group Extension을 제거하고 Windows 기본 작업 표시줄로 원복할까요?\n\n"
            L"(사용자 설정 파일은 %LOCALAPPDATA%\\TaskbarGroupExtension\\에 안전하게 보존됩니다.)",
            kAppName, MB_YESNO | MB_ICONQUESTION);
        if (ans != IDYES) {
            return 0;
        }
    }

    // 1. Stop extension cleanly (restores native taskbar & unloads DLL with zero Explorer restart).
    if (fs::exists(host_exe)) {
        RunProcessWait(L"\"" + host_exe + L"\" --stop", 10000);
        RunProcessWait(L"\"" + host_exe + L"\" --uninstall-autostart", 5000);
        Sleep(400);
    }

    // 2. Remove HKCU Uninstall & Run entries.
    RegDeleteKeyW(HKEY_CURRENT_USER, kUninstallKeyPath);
    HKEY run_key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
            0, KEY_SET_VALUE, &run_key) == ERROR_SUCCESS) {
        RegDeleteValueW(run_key, L"TaskbarGroupExtension");
        RegCloseKey(run_key);
    }

    // 3. Remove Start Menu shortcuts.
    std::error_code ec;
    if (!programs.empty()) {
        fs::remove_all(fs::path(programs) / L"Taskbar Group Extension", ec);
    }

    // 4. Optional user data purge (only when explicitly requested via --purge-data).
    if (purge_data) {
        fs::remove_all(fs::path(local) / L"TaskbarGroupExtension", ec);
    }

    // 5. Remove installed files (schedule deferred cmd cleanup for self Uninstall.exe).
    for (const auto& entry : fs::directory_iterator(install_dir, ec)) {
        if (entry.path().filename() != L"Uninstall.exe") {
            fs::remove_all(entry.path(), ec);
        }
    }
    const std::wstring cleanup =
        L"cmd.exe /c \"ping 127.0.0.1 -n 2 >nul & rmdir /s /q \"" + install_dir + L"\"\"";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW | STARTF_USESTDHANDLES;
    si.wShowWindow = SW_HIDE;
    si.hStdInput = nullptr;
    si.hStdOutput = nullptr;
    si.hStdError = nullptr;
    PROCESS_INFORMATION pi{};
    std::wstring cmd_mut = cleanup;
    if (CreateProcessW(nullptr, cmd_mut.data(), nullptr, nullptr, FALSE,
            CREATE_NO_WINDOW | DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP, nullptr, nullptr, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }

    if (!silent) {
        MessageBoxW(nullptr, L"제거 및 기본 작업 표시줄 원복이 완료되었습니다.", kAppName, MB_OK | MB_ICONINFORMATION);
    }
    return 0;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    using SetProcessDpiAwarenessContextFn = BOOL(WINAPI*)(void*);
    if (const HMODULE u32 = GetModuleHandleW(L"user32.dll")) {
        if (const auto fn = reinterpret_cast<SetProcessDpiAwarenessContextFn>(
                GetProcAddress(u32, "SetProcessDpiAwarenessContext"))) {
            fn(reinterpret_cast<void*>(static_cast<std::intptr_t>(-4)));
        }
    }
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    bool uninstall = false;
    bool silent = false;
    bool no_launch = false;
    bool no_autostart = false;
    bool purge_data = false;
    for (int i = 1; i < argc; ++i) {
        if (std::wcscmp(argv[i], L"--uninstall") == 0) uninstall = true;
        else if (std::wcscmp(argv[i], L"--silent") == 0) silent = true;
        else if (std::wcscmp(argv[i], L"--no-launch") == 0) no_launch = true;
        else if (std::wcscmp(argv[i], L"--no-autostart") == 0) no_autostart = true;
        else if (std::wcscmp(argv[i], L"--purge-data") == 0) purge_data = true;
    }
    if (argv) LocalFree(argv);
    return uninstall ? DoUninstall(silent, purge_data) : DoInstall(silent, no_launch, no_autostart);
}

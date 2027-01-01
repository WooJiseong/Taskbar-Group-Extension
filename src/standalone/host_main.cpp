// TaskbarGroupHost.exe — Non-admin per-user bootstrapper for Taskbar Group Extension (Gate 3).
// - Zero Windows services, zero admin privileges, zero Windhawk dependency.
// - Resolves Taskbar.View.dll PDB symbols OUTSIDE explorer.exe (cache under %LOCALAPPDATA%\TaskbarGroupExtension\cache\symbols\).
// - Injects TaskbarGroupExtension.dll strictly into the current user's desktop explorer.exe.
// - Sleeps at 0% CPU until explorer.exe exits (N11 auto-reattach) or --stop is signaled.

#include "standalone/symbol_resolver.h"

#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <tlhelp32.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace {

constexpr PCWSTR kHostMutexName = L"Local\\TaskbarGroupHostMutex";
constexpr PCWSTR kHostStopEventName = L"Local\\TaskbarGroupHostStop";
constexpr PCWSTR kAutostartValueName = L"TaskbarGroupExtension";
constexpr PCWSTR kDllFileName = L"TaskbarGroupExtension.dll";

std::wstring GetSelfDirectory() {
    wchar_t buf[MAX_PATH]{};
    const DWORD len = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
    std::wstring full(buf, len);
    const auto slash = full.find_last_of(L"\\/");
    return slash != std::wstring::npos ? full.substr(0, slash + 1) : L"";
}

std::wstring GetSelfExePath() {
    wchar_t buf[MAX_PATH]{};
    const DWORD len = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
    return std::wstring(buf, len);
}

DWORD FindDesktopExplorerPid() {
    const HWND shell = GetShellWindow();
    if (!shell) {
        return 0;
    }
    DWORD pid = 0;
    GetWindowThreadProcessId(shell, &pid);
    return pid;
}

bool IsModuleLoadedInProcess(DWORD pid, PCWSTR module_name, std::wstring* out_full_path = nullptr) {
    if (pid == 0) {
        return false;
    }
    const HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, pid);
    if (snap == INVALID_HANDLE_VALUE) {
        return false;
    }
    MODULEENTRY32W me{};
    me.dwSize = sizeof(me);
    bool found = false;
    if (Module32FirstW(snap, &me)) {
        do {
            if (CompareStringOrdinal(me.szModule, -1, module_name, -1, TRUE) == CSTR_EQUAL) {
                found = true;
                if (out_full_path) {
                    *out_full_path = me.szExePath;
                }
                break;
            }
        } while (Module32NextW(snap, &me));
    }
    CloseHandle(snap);
    return found;
}

bool InjectDllIntoExplorer(DWORD explorer_pid, const std::wstring& dll_path) {
    const DWORD attrs = GetFileAttributesW(dll_path.c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        return false;
    }
    if (IsModuleLoadedInProcess(explorer_pid, kDllFileName)) {
        return true;
    }
    const HANDLE proc = OpenProcess(
        PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION | PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ,
        FALSE, explorer_pid);
    if (!proc) {
        return false;
    }
    const std::size_t bytes = (dll_path.size() + 1) * sizeof(wchar_t);
    void* remote_mem = VirtualAllocEx(proc, nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!remote_mem) {
        CloseHandle(proc);
        return false;
    }
    bool ok = false;
    if (WriteProcessMemory(proc, remote_mem, dll_path.c_str(), bytes, nullptr)) {
        const auto load_lib = reinterpret_cast<LPTHREAD_START_ROUTINE>(
            GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW"));
        if (load_lib) {
            const HANDLE thr = CreateRemoteThread(proc, nullptr, 0, load_lib, remote_mem, 0, nullptr);
            if (thr) {
                WaitForSingleObject(thr, 10000);
                CloseHandle(thr);
                ok = true;
            }
        }
    }
    VirtualFreeEx(proc, remote_mem, 0, MEM_RELEASE);
    CloseHandle(proc);
    return ok;
}

struct ChildWindowSize {
    HWND hwnd;
    int width;
    int height;
    int restore_width;
    int restore_height;
};

struct BridgeCollectCtx {
    HWND tray;
    int tray_w;
    int tray_h;
    std::vector<ChildWindowSize> bridges;
};

void EnablePerMonitorDpiAwareness() {
    // Permanent Win10 1703+ / Win11 ABI value for DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 (-4).
    // Prevents Windows cross-DPI virtualization from stretching Shell_TrayWnd's XAML island on 125%/150%+ laptops.
    using SetProcessDpiAwarenessContextFn = BOOL(WINAPI*)(void*);
    if (const HMODULE u32 = GetModuleHandleW(L"user32.dll")) {
        if (const auto fn = reinterpret_cast<SetProcessDpiAwarenessContextFn>(
                GetProcAddress(u32, "SetProcessDpiAwarenessContext"))) {
            if (fn(reinterpret_cast<void*>(static_cast<std::intptr_t>(-4)))) {
                return;
            }
        }
    }
    SetProcessDPIAware();
}

BOOL CALLBACK CollectBridgeWindowsProc(HWND child, LPARAM lparam) {
    auto* ctx = reinterpret_cast<BridgeCollectCtx*>(lparam);
    if (!ctx || GetParent(child) != ctx->tray) {
        return TRUE;
    }
    wchar_t cls[96]{};
    if (GetClassNameW(child, cls, static_cast<int>(std::size(cls))) <= 0 ||
        CompareStringOrdinal(cls, -1, L"Windows.UI.Composition.DesktopWindowContentBridge", -1, TRUE) != CSTR_EQUAL) {
        return TRUE;
    }
    RECT rc{};
    if (GetWindowRect(child, &rc)) {
        const int w = rc.right - rc.left;
        const int h = rc.bottom - rc.top;
        if (w > 200 && h > 16) {
            int rw = w;
            int rh = h;
            if (ctx->tray_w > 200 && ctx->tray_h > 16) {
                if (w >= ctx->tray_w - 2) {
                    rw = ctx->tray_w;
                } else {
                    rw = std::min(w, ctx->tray_w);
                }
                if (h >= ctx->tray_h - 2) {
                    rh = ctx->tray_h;
                } else {
                    rh = std::min(h, ctx->tray_h);
                }
            }
            ctx->bridges.push_back(ChildWindowSize{child, w, h, rw, rh});
        }
    }
    return TRUE;
}

void NudgeTaskbarArrange(DWORD explorer_pid) {
    // Wait briefly for the extension's hooks_ready event before nudging XAML layout.
    wchar_t ev_name[96]{};
    std::swprintf(ev_name, std::size(ev_name), L"Local\\TaskbarGroupExtensionReady-%lu", explorer_pid);
    for (int i = 0; i < 30; ++i) {
        if (const HANDLE ev = OpenEventW(SYNCHRONIZE, FALSE, ev_name)) {
            const DWORD w = WaitForSingleObject(ev, 100);
            CloseHandle(ev);
            if (w == WAIT_OBJECT_0) {
                break;
            }
        } else {
            Sleep(100);
        }
    }
    Sleep(150);
    if (const HWND tray = FindWindowW(L"Shell_TrayWnd", nullptr)) {
        RECT tray_rc{};
        const int tray_w = GetClientRect(tray, &tray_rc) ? (tray_rc.right - tray_rc.left) : 0;
        const int tray_h = (tray_rc.bottom - tray_rc.top);
        BridgeCollectCtx ctx{tray, tray_w, tray_h, {}};
        EnumChildWindows(tray, CollectBridgeWindowsProc, reinterpret_cast<LPARAM>(&ctx));
        constexpr UINT flags = SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE;
        for (const auto& c : ctx.bridges) {
            SetWindowPos(c.hwnd, nullptr, 0, 0, std::max(1, c.restore_width - 1), c.restore_height, flags);
        }
        Sleep(60);
        for (const auto& c : ctx.bridges) {
            SetWindowPos(c.hwnd, nullptr, 0, 0, c.restore_width, c.restore_height, flags);
        }
    }
}

void EnsureCleanRecoveryFileIfMissing() {
    PWSTR raw_local = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &raw_local)) || !raw_local) {
        return;
    }
    std::wstring base = std::wstring(raw_local) + L"\\TaskbarGroupExtension";
    CoTaskMemFree(raw_local);
    CreateDirectoryW(base.c_str(), nullptr);
    const std::wstring rec_dir = base + L"\\recovery";
    CreateDirectoryW(rec_dir.c_str(), nullptr);
    const std::wstring ini = rec_dir + L"\\session-state.ini";
    if (GetFileAttributesW(ini.c_str()) == INVALID_FILE_ATTRIBUTES) {
        WritePrivateProfileStringW(L"LocalStorage", L"renderPending", L"0", ini.c_str());
        WritePrivateProfileStringW(L"LocalStorage", L"ownerPid", L"0", ini.c_str());
        WritePrivateProfileStringW(L"LocalStorage", L"ownerStart", L"0", ini.c_str());
        WritePrivateProfileStringW(L"LocalStorage", L"autoRecoveries", L"0", ini.c_str());
        WritePrivateProfileStringW(L"LocalStorage", L"lastRecoveryUtc", L"0", ini.c_str());
    }
}

bool SignalExtensionStop(DWORD explorer_pid) {
    bool signaled = false;
    if (const HANDLE host_stop = OpenEventW(EVENT_MODIFY_STATE, FALSE, kHostStopEventName)) {
        SetEvent(host_stop);
        CloseHandle(host_stop);
        signaled = true;
    }
    if (explorer_pid != 0) {
        wchar_t stop_name[96]{};
        std::swprintf(stop_name, std::size(stop_name), L"Local\\TaskbarGroupExtensionStop-%lu", explorer_pid);
        if (const HANDLE ext_stop = OpenEventW(EVENT_MODIFY_STATE, FALSE, stop_name)) {
            SetEvent(ext_stop);
            CloseHandle(ext_stop);
            signaled = true;
        }
        // Wait up to 6s for clean DLL unload and native taskbar restore.
        for (int i = 0; i < 30; ++i) {
            if (!IsModuleLoadedInProcess(explorer_pid, kDllFileName)) {
                break;
            }
            Sleep(200);
        }
    }
    return signaled;
}

bool SetAutostart(bool enable) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
            0, KEY_SET_VALUE, &key) != ERROR_SUCCESS) {
        return false;
    }
    LSTATUS st = ERROR_SUCCESS;
    if (enable) {
        const std::wstring cmd = L"\"" + GetSelfExePath() + L"\"";
        st = RegSetValueExW(key, kAutostartValueName, 0, REG_SZ,
            reinterpret_cast<const BYTE*>(cmd.c_str()),
            static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t)));
    } else {
        st = RegDeleteValueW(key, kAutostartValueName);
        if (st == ERROR_FILE_NOT_FOUND) {
            st = ERROR_SUCCESS;
        }
    }
    RegCloseKey(key);
    return st == ERROR_SUCCESS;
}

void WriteCliOutput(const std::string& text) {
    if (text.empty()) {
        return;
    }
    const DWORD len = static_cast<DWORD>(text.size());
    const HANDLE std_out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (std_out && std_out != INVALID_HANDLE_VALUE && GetFileType(std_out) != FILE_TYPE_UNKNOWN) {
        DWORD written = 0;
        WriteFile(std_out, text.data(), len, &written, nullptr);
        return;
    }
    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
        const HANDLE con_out = CreateFileW(L"CONOUT$", GENERIC_WRITE, FILE_SHARE_WRITE,
            nullptr, OPEN_EXISTING, 0, nullptr);
        if (con_out != INVALID_HANDLE_VALUE) {
            DWORD written = 0;
            WriteFile(con_out, text.data(), len, &written, nullptr);
            CloseHandle(con_out);
        }
        FreeConsole();
    }
}

int PrintStatusJson() {
    const DWORD pid = FindDesktopExplorerPid();
    const bool host_running = [&]() {
        const HANDLE m = OpenMutexW(SYNCHRONIZE, FALSE, kHostMutexName);
        if (!m) return false;
        CloseHandle(m);
        return true;
    }();
    const bool dll_loaded = IsModuleLoadedInProcess(pid, kDllFileName);
    std::wstring tv_path;
    const bool tv_loaded = IsModuleLoadedInProcess(pid, L"Taskbar.View.dll", &tv_path);
    bool sym_ready = false;
    if (tv_loaded) {
        if (const auto cache_dir = taskbar_group::standalone::ResolveSymbolCacheDirectory()) {
            if (const auto cv = taskbar_group::standalone::ReadPeCodeViewInfo(tv_path)) {
                sym_ready = taskbar_group::standalone::LoadCachedTaskbarSymbols(
                    cv->timestamp, cv->size_of_image, *cache_dir).has_value();
            }
        }
    }
    bool ready_event = false;
    if (pid != 0) {
        wchar_t ev_name[96]{};
        std::swprintf(ev_name, std::size(ev_name), L"Local\\TaskbarGroupExtensionReady-%lu", pid);
        if (const HANDLE ev = OpenEventW(SYNCHRONIZE, FALSE, ev_name)) {
            ready_event = (WaitForSingleObject(ev, 0) == WAIT_OBJECT_0);
            CloseHandle(ev);
        }
    }
    char buf[384]{};
    const int n = std::snprintf(
        buf, sizeof(buf),
        "{\"hostRunning\":%s,\"explorerPid\":%lu,\"dllLoaded\":%s,\"extensionReady\":%s,\"taskbarViewLoaded\":%s,\"symbolCacheReady\":%s}\n",
        host_running ? "true" : "false",
        static_cast<unsigned long>(pid),
        dll_loaded ? "true" : "false",
        ready_event ? "true" : "false",
        tv_loaded ? "true" : "false",
        sym_ready ? "true" : "false");
    if (n > 0) {
        WriteCliOutput(std::string(buf, static_cast<std::size_t>(std::min<int>(n, static_cast<int>(sizeof(buf) - 1)))));
    }
    return 0;
}

int RunResolveSymbolsOnly() {
    const DWORD pid = FindDesktopExplorerPid();
    std::wstring tv_path;
    if (!IsModuleLoadedInProcess(pid, L"Taskbar.View.dll", &tv_path)) {
        WriteCliOutput("{\"resolved\":false,\"error\":\"Taskbar.View.dll not loaded in desktop explorer\"}\n");
        return 1;
    }
    const auto cache_dir = taskbar_group::standalone::ResolveSymbolCacheDirectory();
    if (!cache_dir) {
        WriteCliOutput("{\"resolved\":false,\"error\":\"symbol cache dir unavailable\"}\n");
        return 1;
    }
    const auto resolved = taskbar_group::standalone::ResolveTaskbarViewSymbols(tv_path, *cache_dir, true);
    if (!resolved) {
        WriteCliOutput("{\"resolved\":false,\"error\":\"symbol resolution failed (fail-closed)\"}\n");
        return 1;
    }
    char buf[384]{};
    const int n = std::snprintf(
        buf, sizeof(buf),
        "{\"resolved\":true,\"symbolCount\":%zu,\"timestamp\":\"0x%08X\",\"sizeOfImage\":\"0x%08X\",\"pdbGuidAge\":\"%s\"}\n",
        resolved->rvas.size(), resolved->timestamp, resolved->size_of_image, resolved->pdb_guid_age.c_str());
    if (n > 0) {
        WriteCliOutput(std::string(buf, static_cast<std::size_t>(std::min<int>(n, static_cast<int>(sizeof(buf) - 1)))));
    }
    return 0;
}

int RunHostLoop(bool once_mode) {
    const HANDLE mutex = CreateMutexW(nullptr, TRUE, kHostMutexName);
    if (!mutex || GetLastError() == ERROR_ALREADY_EXISTS) {
        if (mutex) CloseHandle(mutex);
        return 0;
    }
    const HANDLE stop_event = CreateEventW(nullptr, TRUE, FALSE, kHostStopEventName);
    if (!stop_event) {
        CloseHandle(mutex);
        return 1;
    }
    ResetEvent(stop_event);

    const std::wstring dll_path = GetSelfDirectory() + kDllFileName;
    const auto cache_dir = taskbar_group::standalone::ResolveSymbolCacheDirectory();

    while (WaitForSingleObject(stop_event, 0) != WAIT_OBJECT_0) {
        DWORD pid = FindDesktopExplorerPid();
        if (pid == 0) {
            if (WaitForSingleObject(stop_event, 500) == WAIT_OBJECT_0) break;
            continue;
        }
        std::wstring tv_path;
        for (int wait = 0; wait < 30 && !IsModuleLoadedInProcess(pid, L"Taskbar.View.dll", &tv_path); ++wait) {
            if (WaitForSingleObject(stop_event, 300) == WAIT_OBJECT_0) break;
            pid = FindDesktopExplorerPid();
        }
        if (WaitForSingleObject(stop_event, 0) == WAIT_OBJECT_0) break;

        if (!tv_path.empty() && cache_dir) {
            EnsureCleanRecoveryFileIfMissing();
            const auto symbols = taskbar_group::standalone::ResolveTaskbarViewSymbols(tv_path, *cache_dir, true);
            if (symbols) {
                if (InjectDllIntoExplorer(pid, dll_path)) {
                    NudgeTaskbarArrange(pid);
                }
            } else {
                OutputDebugStringA("TGExtHost: symbol resolution failed; staying Native-only (fail-closed)");
            }
        }
        if (once_mode) {
            break;
        }

        // Wait at 0% CPU until either --stop is signaled or explorer.exe exits (N11 restart recovery).
        const HANDLE hExplorer = OpenProcess(SYNCHRONIZE, FALSE, pid);
        if (hExplorer) {
            HANDLE waits[2]{stop_event, hExplorer};
            const DWORD r = WaitForMultipleObjects(2, waits, FALSE, INFINITE);
            CloseHandle(hExplorer);
            if (r == WAIT_OBJECT_0) {
                break;
            }
            // Explorer exited: wait briefly for replacement Shell_TrayWnd before re-injecting.
            if (WaitForSingleObject(stop_event, 1500) == WAIT_OBJECT_0) {
                break;
            }
        } else {
            if (WaitForSingleObject(stop_event, 2000) == WAIT_OBJECT_0) {
                break;
            }
        }
    }

    CloseHandle(stop_event);
    ReleaseMutex(mutex);
    CloseHandle(mutex);
    return 0;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    EnablePerMonitorDpiAwareness();
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    enum class Action { run_loop, stop, status, resolve_symbols, install_autostart, uninstall_autostart };
    Action action = Action::run_loop;
    bool once_mode = false;
    for (int i = 1; i < argc; ++i) {
        if (std::wcscmp(argv[i], L"--stop") == 0) {
            action = Action::stop;
            break;
        }
        if (std::wcscmp(argv[i], L"--status") == 0) {
            action = Action::status;
            break;
        }
        if (std::wcscmp(argv[i], L"--resolve-symbols") == 0) {
            action = Action::resolve_symbols;
            break;
        }
        if (std::wcscmp(argv[i], L"--install-autostart") == 0) {
            action = Action::install_autostart;
            break;
        }
        if (std::wcscmp(argv[i], L"--uninstall-autostart") == 0) {
            action = Action::uninstall_autostart;
            break;
        }
        if (std::wcscmp(argv[i], L"--once") == 0) {
            once_mode = true;
        }
    }
    if (argv) {
        LocalFree(argv);
    }
    switch (action) {
        case Action::stop:
            SignalExtensionStop(FindDesktopExplorerPid());
            return 0;
        case Action::status:
            return PrintStatusJson();
        case Action::resolve_symbols:
            return RunResolveSymbolsOnly();
        case Action::install_autostart:
            return SetAutostart(true) ? 0 : 1;
        case Action::uninstall_autostart:
            return SetAutostart(false) ? 0 : 1;
        case Action::run_loop:
            return RunHostLoop(once_mode);
    }
    return 0;
}

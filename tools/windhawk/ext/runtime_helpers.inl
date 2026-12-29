// Globals, UTF-8/AUMID helpers, recovery storage, and background settings mutation workers.
// Included inside taskbar-group-extension.wh.cpp anonymous namespace.

struct MsvcRectVector {
    Rect* first{};
    Rect* last{};
    Rect* end{};
};

using PreparedFn = void(WINAPI*)(void*, const ItemsRepeater&, const ItemsRepeaterElementPreparedEventArgs&);
using ClearingFn = void(WINAPI*)(void*, const ItemsRepeater&, const ItemsRepeaterElementClearingEventArgs&);
using ArrangeFn = HRESULT(WINAPI*)(void*, void*, Size, Size*);
using ButtonEnterFn = void(WINAPI*)(void*, const PointerRoutedEventArgs&);
using ButtonActiveFn = void(WINAPI*)(void*, bool);
using ButtonVisualStateFn = void(WINAPI*)(void*);
using ButtonDragStartedFn = void(WINAPI*)(void*, Point);
using ButtonUpdateBoundsFn = void(WINAPI*)(const IInspectable&);
using ButtonHandleContextFn = void(WINAPI*)(const UIElement&, const ContextRequestedEventArgs&);
using UpdateTaskGroupBoundsFn = void(WINAPI*)(void*, const MsvcRectVector*, std::uint64_t, bool);
using LoadLibraryExWFn = HMODULE(WINAPI*)(LPCWSTR, HANDLE, DWORD);

PreparedFn original_prepared{};
ClearingFn original_clearing{};
ArrangeFn original_arrange{};
ButtonEnterFn original_button_enter{};
ButtonActiveFn original_button_active{};
ButtonVisualStateFn original_button_visual_state{};
ButtonDragStartedFn original_button_drag_started{};
ButtonUpdateBoundsFn button_update_bounds{};
ButtonHandleContextFn original_button_handle_context{};
UpdateTaskGroupBoundsFn original_update_task_group_bounds{};
LoadLibraryExWFn original_load_library_ex{};

std::atomic<bool> running{};
std::atomic<bool> uninitializing{};
std::atomic<bool> deferred_waiting{};
std::atomic<bool> taskbar_view_seen{};
bool deferred_mode{};
bool recovery_armed{};
RecoveryRecord armed_record{};

std::mutex recovery_lock;
std::mutex deferred_lock;
std::mutex dispatcher_lock;
std::mutex settings_lock;

agile_ref<CoreDispatcher> owner_dispatcher;
std::optional<SettingsSnapshot> latest_settings;
HMODULE module_lease{};
winrt::handle hooks_ready;
winrt::handle deferred_stop_event;
winrt::handle deferred_thread;
winrt::handle watcher_stop_event;
winrt::handle watcher_thread;
PTP_WORK confirm_work{};
PTP_WORK mutation_work{};
thread_local bool in_load_library_hook{};

void PostSettingsReloadToUi(std::optional<SettingsSnapshot> next);

struct PendingMutation {
    enum class Kind { none, add_empty_group, ungroup, apply_drop, set_group_icon, rename_group, set_bulk_locks };
    Kind kind{Kind::none};
    std::string target_group_id;
    DragTargetSlot drop_source;
    DropPlan drop_plan;
    GroupIcon target_icon;
    std::string new_name;
    std::optional<bool> bulk_launch_locked;
    std::optional<bool> bulk_close_locked;
};
std::mutex mutation_lock;
PendingMutation pending_mutation;

std::wstring Utf8ToWide(std::string_view utf8) {
    if (utf8.empty()) {
        return {};
    }
    const int needed = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (needed <= 0) {
        return {};
    }
    std::wstring wide(static_cast<std::size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), wide.data(), needed);
    return wide;
}

std::string WideToUtf8(std::wstring_view wide) {
    if (wide.empty()) {
        return {};
    }
    const int needed = WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()),
        nullptr, 0, nullptr, nullptr);
    if (needed <= 0) {
        return {};
    }
    std::string utf8(static_cast<std::size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()),
        utf8.data(), needed, nullptr, nullptr);
    return utf8;
}

std::wstring CompactLabel(std::string_view utf8_name, std::wstring_view fallback) {
    const auto wide = Utf8ToWide(utf8_name);
    if (wide.empty()) {
        return std::wstring(fallback);
    }
    if (wide.size() > 6 && wide.starts_with(L"Group ")) {
        std::wstring suffix;
        for (std::size_t i = 6; i < wide.size() && suffix.size() < 3; ++i) {
            if (wide[i] > L' ') {
                suffix.push_back(wide[i]);
            }
        }
        if (!suffix.empty()) {
            return L"G" + suffix;
        }
    }
    // Keep compact 1-3 character label inside a standard 44px taskbar slot.
    std::wstring out;
    for (wchar_t ch : wide) {
        if (ch <= L' ') {
            continue;
        }
        out.push_back(ch);
        if (out.size() >= 3) {
            break;
        }
    }
    return out.empty() ? std::wstring(fallback) : out;
}

std::string ExtractAppId(const UIElement& element) {
    if (!element || get_class_name(element) != L"Taskbar.TaskListButton") {
        return {};
    }
    auto peer = FrameworkElementAutomationPeer::FromElement(element);
    if (!peer) {
        peer = FrameworkElementAutomationPeer::CreatePeerForElement(element);
    }
    if (!peer) {
        return {};
    }
    const auto id = peer.GetAutomationId();
    constexpr std::wstring_view prefix = L"Appid: ";
    const std::wstring_view view(id);
    if (view.size() <= prefix.size() || view.substr(0, prefix.size()) != prefix) {
        return {};
    }
    return WideToUtf8(view.substr(prefix.size()));
}

bool FixedNativeSlot(const UIElement& element) {
    const auto name = element ? get_class_name(element) : hstring{};
    return name == L"Taskbar.TaskbarExtensionElement" || name == L"Taskbar.OverflowToggleButton";
}

StripRect StockBounds(const ItemsRepeater& strip, const FrameworkElement& element) {
    if (!element || element.Visibility() != Visibility::Visible ||
        element.ActualWidth() <= 0 || element.ActualHeight() <= 0) {
        return {};
    }
    const auto size = element.RenderSize();
    const auto rect = element.TransformToVisual(strip).TransformBounds({0, 0, size.Width, size.Height});
    return {rect.X, rect.Y, rect.Width, rect.Height};
}

bool Contains(const StripRect& bounds, Point point) {
    return bounds.width > 0 && bounds.height > 0 &&
        point.X >= bounds.x && point.Y >= bounds.y &&
        point.X < bounds.x + bounds.width && point.Y < bounds.y + bounds.height;
}

Rect ToWinrtRect(const StripRect& r) {
    return {r.x, r.y, r.width, r.height};
}

void LaunchAppByAumid(std::string_view aumid) {
    if (aumid.empty()) {
        return;
    }
    const std::wstring target = L"shell:AppsFolder\\" + Utf8ToWide(aumid);
    SHELLEXECUTEINFOW info{};
    info.cbSize = sizeof(info);
    info.fMask = SEE_MASK_NOASYNC;
    info.lpVerb = L"open";
    info.lpFile = target.c_str();
    info.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&info)) {
        OutputDebugStringA("TGExt: dormant app launch failed");
    }
}

void LaunchManagerApp() {
    std::vector<std::wstring> candidates;
    // 1. Standard non-admin per-user install location (%LOCALAPPDATA%\Programs\TaskbarGroupExtension\)
    PWSTR raw_local = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &raw_local)) && raw_local) {
        std::wstring installed = std::wstring(raw_local) +
            L"\\Programs\\TaskbarGroupExtension\\TaskbarGroup.Manager.exe";
        CoTaskMemFree(raw_local);
        candidates.push_back(std::move(installed));
    }
    // 2. Portable sibling alongside the extension DLL
    if (module_lease) {
        wchar_t dll_path[MAX_PATH]{};
        const DWORD len = GetModuleFileNameW(module_lease, dll_path, static_cast<DWORD>(std::size(dll_path)));
        if (len > 0 && len < std::size(dll_path)) {
            std::wstring dir(dll_path, len);
            if (const auto slash = dir.find_last_of(L"\\/"); slash != std::wstring::npos) {
                candidates.push_back(dir.substr(0, slash + 1) + L"TaskbarGroup.Manager.exe");
            }
        }
    }
    for (const auto& exe : candidates) {
        const DWORD attrs = GetFileAttributesW(exe.c_str());
        if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0) {
            SHELLEXECUTEINFOW info{};
            info.cbSize = sizeof(info);
            info.fMask = SEE_MASK_NOASYNC;
            info.lpVerb = L"open";
            info.lpFile = exe.c_str();
            info.nShow = SW_SHOWNORMAL;
            if (ShellExecuteExW(&info)) {
                OutputDebugStringA("TGExt: launched manager app");
                return;
            }
        }
    }
    OutputDebugStringA("TGExt: manager app executable not found");
}

bool EqualsIgnoreCaseWide(std::wstring_view a, std::wstring_view b) {
    return a.size() == b.size() &&
        CompareStringOrdinal(a.data(), static_cast<int>(a.size()),
            b.data(), static_cast<int>(b.size()), TRUE) == CSTR_EQUAL;
}

bool MatchesAumidOrExeWide(std::wstring_view candidate, std::wstring_view target) {
    if (candidate.empty() || target.empty()) {
        return false;
    }
    if (EqualsIgnoreCaseWide(candidate, target)) {
        return true;
    }
    const auto slash_a = candidate.find_last_of(L"\\/");
    const auto slash_b = target.find_last_of(L"\\/");
    const auto base_a = slash_a == std::wstring_view::npos ? candidate : candidate.substr(slash_a + 1);
    const auto base_b = slash_b == std::wstring_view::npos ? target : target.substr(slash_b + 1);
    return !base_a.empty() && EqualsIgnoreCaseWide(base_a, base_b);
}

std::mutex attention_lock;
std::map<HWND, std::wstring> flashing_windows;

std::wstring ResolveProcessAumid(DWORD pid) {
    if (pid == 0) {
        return {};
    }
    const winrt::handle proc(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid));
    if (!proc) {
        return {};
    }
    using GetAppUserModelIdFn = LONG(WINAPI*)(HANDLE, UINT32*, PWSTR);
    static const auto get_aumid = reinterpret_cast<GetAppUserModelIdFn>(
        GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetApplicationUserModelId"));
    if (get_aumid) {
        UINT32 len = 0;
        if (get_aumid(proc.get(), &len, nullptr) == ERROR_INSUFFICIENT_BUFFER && len > 1 && len <= 256) {
            std::wstring out(len, L'\0');
            if (get_aumid(proc.get(), &len, out.data()) == ERROR_SUCCESS) {
                while (!out.empty() && out.back() == L'\0') out.pop_back();
                if (!out.empty()) {
                    return out;
                }
            }
        }
    }
    wchar_t exe_buf[MAX_PATH]{};
    DWORD exe_len = static_cast<DWORD>(std::size(exe_buf));
    if (QueryFullProcessImageNameW(proc.get(), 0, exe_buf, &exe_len) && exe_len > 0) {
        return std::wstring(exe_buf, exe_len);
    }
    return {};
}

std::wstring ResolveWindowAumid(HWND hwnd) {
    // 1. Check explicit Win32 window property PKEY_AppUserModel_ID.
    static constexpr PROPERTYKEY kPkeyAppUserModelId{
        {0x9F4C2855, 0x9F79, 0x4B39, {0xA8, 0xD0, 0xE1, 0xD4, 0x2D, 0xE1, 0xD5, 0xF3}},
        5,
    };
    com_ptr<IPropertyStore> store;
    if (SUCCEEDED(SHGetPropertyStoreForWindow(hwnd, __uuidof(IPropertyStore), store.put_void())) && store) {
        PROPVARIANT pv{};
        PropVariantInit(&pv);
        if (SUCCEEDED(store->GetValue(kPkeyAppUserModelId, &pv))) {
            std::wstring found;
            if (pv.vt == VT_LPWSTR && pv.pwszVal) {
                found = pv.pwszVal;
            }
            PropVariantClear(&pv);
            if (!found.empty()) {
                return found;
            }
        }
    }
    // 2. For UWP apps hosted in ApplicationFrameWindow, inspect the child CoreWindow's PID.
    wchar_t cls[64]{};
    if (GetClassNameW(hwnd, cls, static_cast<int>(std::size(cls))) > 0 &&
        std::wcscmp(cls, L"ApplicationFrameWindow") == 0) {
        if (const HWND core = FindWindowExW(hwnd, nullptr, L"Windows.UI.Core.CoreWindow", nullptr)) {
            DWORD child_pid{};
            GetWindowThreadProcessId(core, &child_pid);
            if (auto aumid = ResolveProcessAumid(child_pid); !aumid.empty()) {
                return aumid;
            }
        }
    }
    DWORD pid{};
    GetWindowThreadProcessId(hwnd, &pid);
    return ResolveProcessAumid(pid);
}

// F04: Graceful native window-close (WM_CLOSE only; respects unsaved save prompts, never TerminateProcess).
unsigned GracefulCloseAppByAumid(std::string_view aumid) {
    if (aumid.empty()) {
        return 0;
    }
    struct CloseContext {
        std::wstring target;
        DWORD self_pid{};
        unsigned posted{};
    };
    CloseContext ctx{Utf8ToWide(aumid), GetCurrentProcessId(), 0};
    EnumWindows([](HWND hwnd, LPARAM lparam) -> BOOL {
        auto* c = reinterpret_cast<CloseContext*>(lparam);
        if (!IsWindowVisible(hwnd) || GetWindow(hwnd, GW_OWNER) != nullptr) {
            return TRUE;
        }
        const LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
        if ((ex & WS_EX_TOOLWINDOW) != 0) {
            return TRUE;
        }
        DWORD pid{};
        GetWindowThreadProcessId(hwnd, &pid);
        if (pid == c->self_pid) {
            return TRUE;  // Never close Explorer/shell windows
        }
        const std::wstring win_aumid = ResolveWindowAumid(hwnd);
        if (!win_aumid.empty() && EqualsIgnoreCaseWide(win_aumid, c->target)) {
            PostMessageW(hwnd, WM_CLOSE, 0, 0);
            ++c->posted;
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&ctx));
    return ctx.posted;
}

std::optional<ProcessIdentity> CurrentProcessIdentity() {
    FILETIME created{}, exited{}, kernel{}, user{};
    if (!GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user)) {
        return std::nullopt;
    }
    ULARGE_INTEGER ticks{};
    ticks.LowPart = created.dwLowDateTime;
    ticks.HighPart = created.dwHighDateTime;
    return ProcessIdentity{GetCurrentProcessId(), ticks.QuadPart};
}

std::uint64_t CurrentUtcTicks() {
    FILETIME now{};
    GetSystemTimeAsFileTime(&now);
    ULARGE_INTEGER ticks{};
    ticks.LowPart = now.dwLowDateTime;
    ticks.HighPart = now.dwHighDateTime;
    return ticks.QuadPart;
}

bool IsProcessIdentityAlive(std::uint32_t pid, std::uint64_t expected_start_utc) {
    if (pid == 0 || expected_start_utc == 0) {
        return false;
    }
    if (pid == GetCurrentProcessId()) {
        const auto self = CurrentProcessIdentity();
        return self && self->start_utc == expected_start_utc;
    }
    const winrt::handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid));
    if (!process) {
        return GetLastError() == ERROR_ACCESS_DENIED;
    }
    DWORD exit_code{};
    if (!GetExitCodeProcess(process.get(), &exit_code) || exit_code != STILL_ACTIVE) {
        return false;
    }
    FILETIME created{}, exited{}, kernel{}, user{};
    if (!GetProcessTimes(process.get(), &created, &exited, &kernel, &user)) {
        return true;
    }
    ULARGE_INTEGER ticks{};
    ticks.LowPart = created.dwLowDateTime;
    ticks.HighPart = created.dwHighDateTime;
    return ticks.QuadPart == expected_start_utc;
}

std::string ReadStorageAscii(PCWSTR name) {
    wchar_t buffer[256]{};
    const auto length = Wh_GetStringValue(name, buffer, std::size(buffer));
    if (length == 0 || length >= std::size(buffer)) {
        return {};
    }
    std::string result;
    result.reserve(length);
    for (std::size_t index = 0; index < length; ++index) {
        if (buffer[index] > 0x7F) {
            return "?";
        }
        result.push_back(static_cast<char>(buffer[index]));
    }
    return result;
}

bool WriteRecoveryRecord(const RecoveryRecord& record) {
    const auto write_u64 = [](PCWSTR name, std::uint64_t value) {
        wchar_t text[32]{};
        std::swprintf(text, std::size(text), L"%llu", static_cast<unsigned long long>(value));
        return Wh_SetStringValue(name, text) != FALSE;
    };
    const auto pending = static_cast<std::uint64_t>(static_cast<int>(record.state));
    if (record.state == RecoveryMarkerState::unconfirmed) {
        return write_u64(L"renderPending", pending) &&
            write_u64(L"ownerPid", record.owner_pid) &&
            write_u64(L"ownerStart", record.owner_start_utc) &&
            write_u64(L"autoRecoveries", record.auto_recoveries) &&
            write_u64(L"lastRecoveryUtc", record.last_recovery_utc);
    }
    return write_u64(L"ownerPid", record.owner_pid) &&
        write_u64(L"ownerStart", record.owner_start_utc) &&
        write_u64(L"autoRecoveries", record.auto_recoveries) &&
        write_u64(L"lastRecoveryUtc", record.last_recovery_utc) &&
        write_u64(L"renderPending", pending);
}

RecoveryDecision CheckRecoveryStartup() {
    const auto render_pending = ReadStorageAscii(L"renderPending");
    const auto owner_pid = ReadStorageAscii(L"ownerPid");
    const auto owner_start = ReadStorageAscii(L"ownerStart");
    const auto auto_recoveries = ReadStorageAscii(L"autoRecoveries");
    const auto last_recovery = ReadStorageAscii(L"lastRecoveryUtc");
    const RawRecoveryFields raw{
        render_pending, owner_pid, owner_start, auto_recoveries, last_recovery,
    };
    const auto parsed = ParseRecoveryRecord(raw);
    const bool previous_alive = parsed && parsed->state == RecoveryMarkerState::confirmed_healthy
        ? IsProcessIdentityAlive(parsed->owner_pid, parsed->owner_start_utc)
        : false;
    const auto self = CurrentProcessIdentity();
    if (!self) {
        return {RecoveryDecisionKind::reject_invalid_record, std::nullopt};
    }
    return EvaluateRecoveryStartup(raw, *self, CurrentUtcTicks(), previous_alive);
}

void CALLBACK ConfirmHealthyWorkCallback(PTP_CALLBACK_INSTANCE, PVOID, PTP_WORK) {
    const std::scoped_lock lock(recovery_lock);
    if (!running.load(std::memory_order_acquire) || uninitializing.load(std::memory_order_acquire) ||
        !recovery_armed) {
        return;
    }
    const auto confirmed = ConfirmHealthyRecord(armed_record);
    if (WriteRecoveryRecord(confirmed)) {
        armed_record = confirmed;
        OutputDebugStringA("TGExt: session confirmed healthy");
    }
}

void CALLBACK SettingsMutationWorkCallback(PTP_CALLBACK_INSTANCE, PVOID, PTP_WORK) {
    PendingMutation work;
    {
        const std::scoped_lock lock(mutation_lock);
        work = std::exchange(pending_mutation, {});
    }
    if (work.kind == PendingMutation::Kind::none ||
        !running.load(std::memory_order_acquire) || uninitializing.load(std::memory_order_acquire)) {
        return;
    }
    const auto current = ReadCurrentUserSettings();
    if (!current) {
        OutputDebugStringA("TGExt: mutation skipped because settings could not be read");
        return;
    }
    std::optional<SettingsSnapshot> next;
    if (work.kind == PendingMutation::Kind::add_empty_group) {
        const auto new_id = GenerateSettingsId();
        if (!new_id) {
            return;
        }
        const std::string name = "Group " + std::to_string(current->groups.size() + 1);
        next = AddGroup(*current, *new_id, name);
    } else if (work.kind == PendingMutation::Kind::ungroup) {
        next = Ungroup(*current, work.target_group_id);
    } else if (work.kind == PendingMutation::Kind::apply_drop) {
        const std::string default_name = "Group " + std::to_string(current->groups.size() + 1);
        next = ApplyDrop(*current, work.drop_source, work.drop_plan, GenerateSettingsId, default_name);
    } else if (work.kind == PendingMutation::Kind::set_group_icon) {
        next = SetGroupIcon(*current, work.target_group_id, work.target_icon);
    } else if (work.kind == PendingMutation::Kind::rename_group) {
        next = RenameGroup(*current, work.target_group_id, work.new_name);
    } else if (work.kind == PendingMutation::Kind::set_bulk_locks) {
        next = SetGroupBulkLocks(*current, work.target_group_id, work.bulk_launch_locked, work.bulk_close_locked);
    }
    if (!next) {
        OutputDebugStringA("TGExt: mutation rejected by validator");
        return;
    }
    const auto written = WriteCurrentUserSettings(*next, current->revision);
    if (written) {
        if (work.kind == PendingMutation::Kind::add_empty_group) {
            OutputDebugStringA("TGExt: persisted new empty group");
        } else if (work.kind == PendingMutation::Kind::ungroup) {
            OutputDebugStringA("TGExt: persisted ungroup");
        } else if (work.kind == PendingMutation::Kind::set_group_icon) {
            OutputDebugStringA("TGExt: persisted group icon change");
            PostSettingsReloadToUi(written);
        } else if (work.kind == PendingMutation::Kind::rename_group) {
            OutputDebugStringA("TGExt: persisted group rename");
            PostSettingsReloadToUi(written);
        } else if (work.kind == PendingMutation::Kind::set_bulk_locks) {
            OutputDebugStringA("TGExt: persisted group bulk lock change");
            PostSettingsReloadToUi(written);
        } else {
            OutputDebugStringA("TGExt: persisted drag-and-drop mutation");
        }
    } else {
        OutputDebugStringA("TGExt: atomic settings write failed");
    }
}

void SubmitSettingsMutation(PendingMutation::Kind kind, std::string group_id = {}) {
    if (!mutation_work) {
        return;
    }
    {
        const std::scoped_lock lock(mutation_lock);
        pending_mutation = {kind, std::move(group_id), {}, {}, {}, {}, std::nullopt, std::nullopt};
    }
    SubmitThreadpoolWork(mutation_work);
}

void SubmitGroupIconMutation(std::string group_id, GroupIcon icon) {
    if (!mutation_work) {
        return;
    }
    {
        const std::scoped_lock lock(mutation_lock);
        pending_mutation = {PendingMutation::Kind::set_group_icon, std::move(group_id), {}, {}, std::move(icon), {}, std::nullopt, std::nullopt};
    }
    SubmitThreadpoolWork(mutation_work);
}

void SubmitGroupRenameMutation(std::string group_id, std::string new_name) {
    if (!mutation_work) {
        return;
    }
    {
        const std::scoped_lock lock(mutation_lock);
        pending_mutation = {PendingMutation::Kind::rename_group, std::move(group_id), {}, {}, {}, std::move(new_name), std::nullopt, std::nullopt};
    }
    SubmitThreadpoolWork(mutation_work);
}

void SubmitGroupBulkLockMutation(std::string group_id, std::optional<bool> launch_locked, std::optional<bool> close_locked) {
    if (!mutation_work) {
        return;
    }
    {
        const std::scoped_lock lock(mutation_lock);
        pending_mutation = {PendingMutation::Kind::set_bulk_locks, std::move(group_id), {}, {}, {}, {}, launch_locked, close_locked};
    }
    SubmitThreadpoolWork(mutation_work);
}

void SubmitDropMutation(DragTargetSlot source, DropPlan plan) {
    if (!mutation_work) {
        return;
    }
    {
        const std::scoped_lock lock(mutation_lock);
        pending_mutation = {PendingMutation::Kind::apply_drop, {}, std::move(source), std::move(plan), {}, {}, std::nullopt, std::nullopt};
    }
    SubmitThreadpoolWork(mutation_work);
}

DWORD JumpListWindowThread(HWND window) {
    if (!window || !IsWindowVisible(window)) {
        return 0;
    }
    wchar_t window_class[64]{};
    if (!GetClassNameW(window, window_class, std::size(window_class)) ||
        std::wcscmp(window_class, L"Windows.UI.Core.CoreWindow") != 0) {
        return 0;
    }
    DWORD process_id{};
    const auto thread = GetWindowThreadProcessId(window, &process_id);
    const winrt::handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process_id));
    wchar_t path[MAX_PATH]{};
    DWORD size = std::size(path);
    wchar_t system[MAX_PATH]{};
    const auto prefix = GetSystemWindowsDirectoryW(system, std::size(system));
    constexpr std::wstring_view suffix =
        L"\\SystemApps\\ShellExperienceHost_cw5n1h2txyewy\\ShellExperienceHost.exe";
    if (!process || !prefix || prefix >= std::size(system) ||
        !QueryFullProcessImageNameW(process.get(), 0, path, &size) || size != prefix + suffix.size() ||
        CompareStringOrdinal(path, prefix, system, prefix, TRUE) != CSTR_EQUAL ||
        CompareStringOrdinal(path + prefix, -1, suffix.data(), -1, TRUE) != CSTR_EQUAL) {
        return 0;
    }
    return thread;
}

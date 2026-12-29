#include "standalone/symbol_resolver.h"

#include <nlohmann/json.hpp>

#include <windows.h>
#include <dbghelp.h>
#include <shlobj.h>
#include <winhttp.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <memory>
#include <set>
#include <vector>

namespace taskbar_group::standalone {
namespace {

using Json = nlohmann::json;

struct CvInfoPdb70 {
    DWORD cv_signature;  // 'SDSR' (0x53445352)
    GUID signature;
    DWORD age;
    char pdb_file_name[1];
};

constexpr std::array<const char*, 3> kMandatorySymbols = {
    "?OnElementPrepared@TaskbarFrame@implementation@Taskbar@winrt@@"
    "AEAAXAEBUItemsRepeater@Controls@Xaml@UI@Microsoft@4@AEBUItemsRepeaterElementPreparedEventArgs@67894@@Z",
    "?OnElementClearing@TaskbarFrame@implementation@Taskbar@winrt@@"
    "AEAAXAEBUItemsRepeater@Controls@Xaml@UI@Microsoft@4@AEBUItemsRepeaterElementClearingEventArgs@67894@@Z",
    "?ArrangeOverride@?$produce@UTaskbarCollapsibleLayout@implementation@Taskbar@winrt@@"
    "UIVirtualizingLayoutOverrides@Controls@Xaml@UI@Microsoft@4@@impl@winrt@@UEAAHPEAXUSize@Foundation@Windows@3@PEAU4563@@Z",
};

constexpr std::array<const char*, 10> kAllSymbols = {
    kMandatorySymbols[0],
    kMandatorySymbols[1],
    kMandatorySymbols[2],
    "?OnPointerEntered@TaskListButton@implementation@Taskbar@winrt@@QEAAXAEBUPointerRoutedEventArgs@Input@Xaml@UI@Windows@4@@Z",
    "?IsActive@TaskListButton@implementation@Taskbar@winrt@@QEAAX_N@Z",
    "?ApplyIconVisualState@TaskListButton@implementation@Taskbar@winrt@@AEAAXXZ",
    "?OnDragStartedGesture@TaskListButton@implementation@Taskbar@winrt@@AEAAXUPoint@Foundation@Windows@4@@Z",
    "?UpdateBounds@TaskListButtonHandlers@implementation@Taskbar@winrt@@CAXAEBUIInspectable@Foundation@Windows@4@@Z",
    "?HandleContextRequested@TaskListButtonHandlers@implementation@Taskbar@winrt@@SAXAEBUUIElement@Xaml@UI@Windows@4@AEBUContextRequestedEventArgs@Input@6784@@Z",
    "?UpdateTaskGroupBounds@TaskbarController@implementation@Taskbar@winrt@@QEAAXAEBV?$vector@URect@Foundation@Windows@winrt@@V?$allocator@URect@Foundation@Windows@winrt@@@std@@@std@@U?$pair@II@6@_N@Z",
};

bool EnsureDirRecursive(const std::wstring& path) {
    if (CreateDirectoryW(path.c_str(), nullptr) || GetLastError() == ERROR_ALREADY_EXISTS) {
        return true;
    }
    const auto slash = path.find_last_of(L"\\/");
    if (slash == std::wstring::npos || slash <= 2) {
        return false;
    }
    if (!EnsureDirRecursive(path.substr(0, slash))) {
        return false;
    }
    return CreateDirectoryW(path.c_str(), nullptr) || GetLastError() == ERROR_ALREADY_EXISTS;
}

std::wstring AsciiToWide(std::string_view s) {
    std::wstring w;
    w.reserve(s.size());
    for (char c : s) {
        w.push_back(static_cast<wchar_t>(static_cast<unsigned char>(c)));
    }
    return w;
}

std::wstring CacheJsonPath(const std::wstring& cache_dir, std::uint32_t ts, std::uint32_t size) {
    wchar_t name[96]{};
    std::swprintf(name, std::size(name), L"\\rva-%08X-%08X.json", ts, size);
    return cache_dir + name;
}

bool ValidateResolvedTable(const ResolvedSymbolTable& tbl, std::uint32_t text_start, std::uint32_t text_end) {
    for (const char* req : kMandatorySymbols) {
        const auto it = tbl.rvas.find(req);
        if (it == tbl.rvas.end()) {
            return false;
        }
        if (text_end > text_start && (it->second < text_start || it->second >= text_end)) {
            return false;
        }
        if (it->second == 0 || it->second >= tbl.size_of_image) {
            return false;
        }
    }
    for (const auto& [name, rva] : tbl.rvas) {
        if (rva == 0 || rva >= tbl.size_of_image) {
            return false;
        }
    }
    return true;
}

std::optional<std::uint32_t> RvaToFileOffset(
    std::uint32_t rva, const IMAGE_SECTION_HEADER* sections, WORD num_sections) {
    for (WORD i = 0; i < num_sections; ++i) {
        const std::uint32_t va = sections[i].VirtualAddress;
        const std::uint32_t span = std::max(sections[i].Misc.VirtualSize, sections[i].SizeOfRawData);
        if (rva >= va && rva < va + span) {
            return sections[i].PointerToRawData + (rva - va);
        }
    }
    return std::nullopt;
}

bool DownloadPdbFromMicrosoftSymbolServer(
    const PeCodeViewInfo& cv, const std::wstring& dest_pdb_path) {
    const std::wstring path = L"/download/symbols/" + AsciiToWide(cv.pdb_name) +
        L"/" + AsciiToWide(cv.guid_age) + L"/" + AsciiToWide(cv.pdb_name);

    const HINTERNET hSession = WinHttpOpen(
        L"TaskbarGroupExtension/1.0",
        WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
        WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS,
        0);
    if (!hSession) {
        return false;
    }
    struct HttpClose {
        void operator()(HINTERNET h) const { if (h) WinHttpCloseHandle(h); }
    };
    const std::unique_ptr<void, HttpClose> session(hSession);
    WinHttpSetTimeouts(hSession, 10000, 10000, 15000, 30000);

    const HINTERNET hConnect = WinHttpConnect(hSession, L"msdl.microsoft.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!hConnect) {
        return false;
    }
    const std::unique_ptr<void, HttpClose> connect(hConnect);

    const HINTERNET hRequest = WinHttpOpenRequest(
        hConnect, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!hRequest) {
        return false;
    }
    const std::unique_ptr<void, HttpClose> request(hRequest);

    DWORD redirect_policy = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(hRequest, WINHTTP_OPTION_REDIRECT_POLICY, &redirect_policy, sizeof(redirect_policy));

    if (!WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(hRequest, nullptr)) {
        return false;
    }

    DWORD status = 0;
    DWORD status_len = sizeof(status);
    if (!WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX, &status, &status_len, WINHTTP_NO_HEADER_INDEX) ||
        status != 200) {
        return false;
    }

    const auto slash = dest_pdb_path.find_last_of(L"\\/");
    if (slash != std::wstring::npos && !EnsureDirRecursive(dest_pdb_path.substr(0, slash))) {
        return false;
    }

    const std::wstring tmp_path = dest_pdb_path + L".tmp";
    const HANDLE hFile = CreateFileW(tmp_path.c_str(), GENERIC_WRITE, 0, nullptr,
        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) {
        return false;
    }

    bool ok = true;
    std::uint64_t total_written = 0;
    constexpr std::uint64_t kMaxPdbBytes = 128ULL * 1024ULL * 1024ULL;
    std::vector<char> buf(65536);
    for (;;) {
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(hRequest, &avail)) {
            ok = false;
            break;
        }
        if (avail == 0) {
            break;
        }
        if (avail > buf.size()) {
            buf.resize(avail);
        }
        DWORD read_now = 0;
        if (!WinHttpReadData(hRequest, buf.data(), avail, &read_now)) {
            ok = false;
            break;
        }
        if (read_now == 0) {
            break;
        }
        total_written += read_now;
        if (total_written > kMaxPdbBytes) {
            ok = false;
            break;
        }
        DWORD written = 0;
        if (!WriteFile(hFile, buf.data(), read_now, &written, nullptr) || written != read_now) {
            ok = false;
            break;
        }
    }
    CloseHandle(hFile);

    if (!ok || total_written < 1024) {
        DeleteFileW(tmp_path.c_str());
        return false;
    }
    if (!MoveFileExW(tmp_path.c_str(), dest_pdb_path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmp_path.c_str());
        return false;
    }
    return true;
}

bool WriteRvaCacheAtomic(const std::wstring& path, const ResolvedSymbolTable& tbl) {
    Json rvas = Json::object();
    for (const auto& [name, rva] : tbl.rvas) {
        rvas[name] = rva;
    }
    const Json root{
        {"schemaVersion", 1},
        {"timestamp", tbl.timestamp},
        {"sizeOfImage", tbl.size_of_image},
        {"pdbGuidAge", tbl.pdb_guid_age},
        {"rvas", std::move(rvas)},
    };
    const std::string text = root.dump(2);
    const std::wstring tmp = path + L".tmp";
    const HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        return false;
    }
    DWORD written = 0;
    const bool ok = WriteFile(h, text.data(), static_cast<DWORD>(text.size()), &written, nullptr) &&
        written == text.size() && FlushFileBuffers(h);
    CloseHandle(h);
    if (!ok) {
        DeleteFileW(tmp.c_str());
        return false;
    }
    if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmp.c_str());
        return false;
    }
    return true;
}

}  // namespace

std::optional<std::wstring> ResolveSymbolCacheDirectory() {
    PWSTR raw_local = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &raw_local)) || !raw_local) {
        return std::nullopt;
    }
    std::wstring dir = std::wstring(raw_local) + L"\\TaskbarGroupExtension\\cache\\symbols";
    CoTaskMemFree(raw_local);
    if (!EnsureDirRecursive(dir)) {
        return std::nullopt;
    }
    return dir;
}

std::optional<PeCodeViewInfo> ReadPeCodeViewInfo(const std::wstring& dll_path) {
    const HANDLE h = CreateFileW(dll_path.c_str(), GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        return std::nullopt;
    }
    const std::unique_ptr<void, decltype(&CloseHandle)> file(h, CloseHandle);
    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart < 512 || sz.QuadPart > 64LL * 1024LL * 1024LL) {
        return std::nullopt;
    }
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(sz.QuadPart));
    DWORD read = 0;
    if (!ReadFile(h, bytes.data(), static_cast<DWORD>(bytes.size()), &read, nullptr) || read != bytes.size()) {
        return std::nullopt;
    }

    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(bytes.data());
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < static_cast<LONG>(sizeof(IMAGE_DOS_HEADER)) ||
        static_cast<std::size_t>(dos->e_lfanew) + sizeof(IMAGE_NT_HEADERS64) > bytes.size()) {
        return std::nullopt;
    }
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(bytes.data() + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE ||
        nt->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 ||
        nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
        return std::nullopt;
    }

    const auto* sections = IMAGE_FIRST_SECTION(nt);
    const WORD num_sections = nt->FileHeader.NumberOfSections;
    if (reinterpret_cast<const std::uint8_t*>(sections + num_sections) > bytes.data() + bytes.size()) {
        return std::nullopt;
    }

    PeCodeViewInfo info;
    info.timestamp = nt->FileHeader.TimeDateStamp;
    info.size_of_image = nt->OptionalHeader.SizeOfImage;
    for (WORD i = 0; i < num_sections; ++i) {
        if ((sections[i].Characteristics & IMAGE_SCN_MEM_EXECUTE) != 0) {
            const std::uint32_t s_start = sections[i].VirtualAddress;
            const std::uint32_t s_end = s_start + std::max(sections[i].Misc.VirtualSize, sections[i].SizeOfRawData);
            if (info.text_rva_end == 0 || s_start < info.text_rva_start) {
                info.text_rva_start = s_start;
            }
            if (s_end > info.text_rva_end) {
                info.text_rva_end = s_end;
            }
        }
    }

    const auto& dbg_dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_DEBUG];
    if (dbg_dir.VirtualAddress == 0 || dbg_dir.Size < sizeof(IMAGE_DEBUG_DIRECTORY)) {
        return std::nullopt;
    }
    const auto dbg_off = RvaToFileOffset(dbg_dir.VirtualAddress, sections, num_sections);
    if (!dbg_off || *dbg_off + dbg_dir.Size > bytes.size()) {
        return std::nullopt;
    }

    const std::size_t count = dbg_dir.Size / sizeof(IMAGE_DEBUG_DIRECTORY);
    const auto* entries = reinterpret_cast<const IMAGE_DEBUG_DIRECTORY*>(bytes.data() + *dbg_off);
    for (std::size_t i = 0; i < count; ++i) {
        if (entries[i].Type != IMAGE_DEBUG_TYPE_CODEVIEW || entries[i].SizeOfData < sizeof(CvInfoPdb70)) {
            continue;
        }
        const std::size_t off = entries[i].PointerToRawData;
        if (off + entries[i].SizeOfData > bytes.size()) {
            continue;
        }
        const auto* cv = reinterpret_cast<const CvInfoPdb70*>(bytes.data() + off);
        if (cv->cv_signature != 0x53445352u) {  // "RSDS"
            continue;
        }
        const std::size_t max_name = entries[i].SizeOfData - offsetof(CvInfoPdb70, pdb_file_name);
        std::string raw_name;
        for (std::size_t k = 0; k < max_name && cv->pdb_file_name[k] != '\0'; ++k) {
            raw_name.push_back(cv->pdb_file_name[k]);
        }
        if (const auto slash = raw_name.find_last_of("\\/"); slash != std::string::npos) {
            raw_name = raw_name.substr(slash + 1);
        }
        if (raw_name.empty()) {
            continue;
        }
        char guid_buf[64]{};
        std::snprintf(guid_buf, sizeof(guid_buf),
            "%08lX%04X%04X%02X%02X%02X%02X%02X%02X%02X%02X%lX",
            static_cast<unsigned long>(cv->signature.Data1),
            cv->signature.Data2, cv->signature.Data3,
            cv->signature.Data4[0], cv->signature.Data4[1],
            cv->signature.Data4[2], cv->signature.Data4[3],
            cv->signature.Data4[4], cv->signature.Data4[5],
            cv->signature.Data4[6], cv->signature.Data4[7],
            static_cast<unsigned long>(cv->age));
        info.pdb_name = std::move(raw_name);
        info.guid_age = guid_buf;
        return info;
    }
    return std::nullopt;
}

std::optional<ResolvedSymbolTable> LoadCachedTaskbarSymbols(
    std::uint32_t timestamp, std::uint32_t size_of_image, const std::wstring& cache_dir) {
    const std::wstring path = CacheJsonPath(cache_dir, timestamp, size_of_image);
    const HANDLE h = CreateFileW(path.c_str(), GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        return std::nullopt;
    }
    const std::unique_ptr<void, decltype(&CloseHandle)> file(h, CloseHandle);
    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart <= 0 || sz.QuadPart > 1024 * 1024) {
        return std::nullopt;
    }
    std::string text(static_cast<std::size_t>(sz.QuadPart), '\0');
    DWORD read = 0;
    if (!ReadFile(h, text.data(), static_cast<DWORD>(text.size()), &read, nullptr) || read != text.size()) {
        return std::nullopt;
    }
    try {
        const auto root = Json::parse(text);
        if (!root.is_object() || root.value("schemaVersion", 0) != 1 ||
            root.value("timestamp", 0u) != timestamp ||
            root.value("sizeOfImage", 0u) != size_of_image ||
            !root.contains("rvas") || !root["rvas"].is_object()) {
            return std::nullopt;
        }
        ResolvedSymbolTable tbl;
        tbl.timestamp = timestamp;
        tbl.size_of_image = size_of_image;
        tbl.pdb_guid_age = root.value("pdbGuidAge", std::string{});
        for (const auto& [k, v] : root["rvas"].items()) {
            if (!v.is_number_unsigned()) {
                return std::nullopt;
            }
            tbl.rvas.emplace(k, v.get<std::uint32_t>());
        }
        if (!ValidateResolvedTable(tbl, 0, 0)) {
            return std::nullopt;
        }
        return tbl;
    } catch (...) {
        return std::nullopt;
    }
}

std::optional<ResolvedSymbolTable> ResolveTaskbarViewSymbols(
    const std::wstring& dll_path, const std::wstring& cache_dir, bool allow_download) {
    const auto cv = ReadPeCodeViewInfo(dll_path);
    if (!cv) {
        return std::nullopt;
    }

    // 1. Fast offline path: reuse already-verified RVA cache for this exact DLL build.
    if (auto cached = LoadCachedTaskbarSymbols(cv->timestamp, cv->size_of_image, cache_dir)) {
        if (cached->pdb_guid_age == cv->guid_age &&
            ValidateResolvedTable(*cached, cv->text_rva_start, cv->text_rva_end)) {
            return cached;
        }
    }

    // 2. Ensure exact matching PDB exists locally (download via WinHTTP if missing and allowed).
    const std::wstring pdb_dir = cache_dir + L"\\" + AsciiToWide(cv->pdb_name) + L"\\" + AsciiToWide(cv->guid_age);
    const std::wstring pdb_path = pdb_dir + L"\\" + AsciiToWide(cv->pdb_name);
    const DWORD attrs = GetFileAttributesW(pdb_path.c_str());
    const bool pdb_exists = attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0;
    if (!pdb_exists) {
        if (!allow_download || !DownloadPdbFromMicrosoftSymbolServer(*cv, pdb_path)) {
            return std::nullopt;
        }
    }

    // 3. Load System32\dbghelp.dll dynamically so explorer.exe never imports it.
    const HMODULE dbghelp = LoadLibraryW(L"dbghelp.dll");
    if (!dbghelp) {
        return std::nullopt;
    }
    struct FreeLib {
        void operator()(HMODULE m) const { if (m) FreeLibrary(m); }
    };
    const std::unique_ptr<HINSTANCE__, FreeLib> dbg_guard(dbghelp);

    using SymSetOptionsFn = DWORD(WINAPI*)(DWORD);
    using SymInitializeWFn = BOOL(WINAPI*)(HANDLE, PCWSTR, BOOL);
    using SymCleanupFn = BOOL(WINAPI*)(HANDLE);
    using SymLoadModuleExWFn = DWORD64(WINAPI*)(HANDLE, HANDLE, PCWSTR, PCWSTR, DWORD64, DWORD, PMODLOAD_DATA, DWORD);
    using SymEnumSymbolsFn = BOOL(WINAPI*)(HANDLE, ULONG64, PCSTR, PSYM_ENUMERATESYMBOLS_CALLBACK, PVOID);

    const auto pSymSetOptions = reinterpret_cast<SymSetOptionsFn>(GetProcAddress(dbghelp, "SymSetOptions"));
    const auto pSymInitializeW = reinterpret_cast<SymInitializeWFn>(GetProcAddress(dbghelp, "SymInitializeW"));
    const auto pSymCleanup = reinterpret_cast<SymCleanupFn>(GetProcAddress(dbghelp, "SymCleanup"));
    const auto pSymLoadModuleExW = reinterpret_cast<SymLoadModuleExWFn>(GetProcAddress(dbghelp, "SymLoadModuleExW"));
    const auto pSymEnumSymbols = reinterpret_cast<SymEnumSymbolsFn>(GetProcAddress(dbghelp, "SymEnumSymbols"));
    if (!pSymSetOptions || !pSymInitializeW || !pSymCleanup || !pSymLoadModuleExW || !pSymEnumSymbols) {
        return std::nullopt;
    }

    // Unique pseudo-handle per call so we don't collide with any process-wide symbol state.
    const HANDLE sym_handle = reinterpret_cast<HANDLE>(static_cast<ULONG_PTR>(GetCurrentThreadId()) | 0x70000000ULL);
    // Keep decorated names intact (DO NOT set SYMOPT_UNDNAME) so exact mangled names match 1:1.
    pSymSetOptions(SYMOPT_EXACT_SYMBOLS | SYMOPT_NO_UNQUALIFIED_LOADS | SYMOPT_FAIL_CRITICAL_ERRORS);
    if (!pSymInitializeW(sym_handle, pdb_dir.c_str(), FALSE)) {
        return std::nullopt;
    }

    constexpr DWORD64 kBase = 0x100000000ULL;
    const DWORD64 mod_base = pSymLoadModuleExW(
        sym_handle, nullptr, dll_path.c_str(), nullptr, kBase, cv->size_of_image, nullptr, 0);
    if (mod_base == 0) {
        pSymCleanup(sym_handle);
        return std::nullopt;
    }

    struct EnumCtx {
        DWORD64 base;
        std::set<std::string_view> wanted;
        std::map<std::string, std::uint32_t> found;
    };
    EnumCtx ctx{mod_base, {}, {}};
    for (const char* sym : kAllSymbols) {
        ctx.wanted.insert(sym);
    }

    pSymEnumSymbols(sym_handle, mod_base, "*",
        [](PSYMBOL_INFO pSymInfo, ULONG, PVOID UserContext) -> BOOL {
            auto* c = reinterpret_cast<EnumCtx*>(UserContext);
            if (!pSymInfo || pSymInfo->NameLen == 0 || pSymInfo->Address <= c->base) {
                return TRUE;
            }
            const std::string_view name(pSymInfo->Name, pSymInfo->NameLen);
            if (c->wanted.contains(name)) {
                c->found[std::string(name)] = static_cast<std::uint32_t>(pSymInfo->Address - c->base);
            }
            return c->found.size() < c->wanted.size() ? TRUE : FALSE;
        }, &ctx);
    pSymCleanup(sym_handle);

    ResolvedSymbolTable result;
    result.timestamp = cv->timestamp;
    result.size_of_image = cv->size_of_image;
    result.pdb_guid_age = cv->guid_age;
    result.rvas = std::move(ctx.found);
    if (!ValidateResolvedTable(result, cv->text_rva_start, cv->text_rva_end)) {
        return std::nullopt;
    }
    (void)WriteRvaCacheAtomic(CacheJsonPath(cache_dir, cv->timestamp, cv->size_of_image), result);
    return result;
}

}  // namespace taskbar_group::standalone

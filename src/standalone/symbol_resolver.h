#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace taskbar_group::standalone {

struct PeCodeViewInfo {
    std::uint32_t timestamp{};
    std::uint32_t size_of_image{};
    std::uint32_t text_rva_start{};
    std::uint32_t text_rva_end{};
    std::string pdb_name;
    std::string guid_age;  // 32 uppercase hex GUID + uppercase hex age
};

struct ResolvedSymbolTable {
    std::uint32_t timestamp{};
    std::uint32_t size_of_image{};
    std::string pdb_guid_age;
    // Decorated C++ symbol name -> RVA inside Taskbar.View.dll
    std::map<std::string, std::uint32_t> rvas;
};

// Reads PE64 headers and CodeView RSDS debug record from a DLL file on disk.
[[nodiscard]] std::optional<PeCodeViewInfo> ReadPeCodeViewInfo(const std::wstring& dll_path);

// Returns %LOCALAPPDATA%\TaskbarGroupExtension\cache\symbols (creating directories if needed).
[[nodiscard]] std::optional<std::wstring> ResolveSymbolCacheDirectory();

// Loads a pre-resolved RVA cache for a mapped module without touching network or dbghelp.dll.
// Safe to call inside explorer.exe.
[[nodiscard]] std::optional<ResolvedSymbolTable> LoadCachedTaskbarSymbols(
    std::uint32_t timestamp, std::uint32_t size_of_image, const std::wstring& cache_dir);

// Resolves all required Taskbar.View.dll symbols outside explorer.exe using local cache first,
// downloading the exact matching official Microsoft PDB via WinHTTP when allow_download is true,
// and parsing symbols with built-in System32\dbghelp.dll. Returns std::nullopt (fail-closed) if
// any mandatory symbol is missing or outside executable code.
[[nodiscard]] std::optional<ResolvedSymbolTable> ResolveTaskbarViewSymbols(
    const std::wstring& dll_path, const std::wstring& cache_dir, bool allow_download);

}  // namespace taskbar_group::standalone

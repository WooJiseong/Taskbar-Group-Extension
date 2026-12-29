#pragma once

// Standalone Windhawk-free platform shim for TaskbarGroupExtension.dll.
// Maps the 7 hook/symbol/storage primitives directly to MinHook (BSD-2-Clause),
// pre-resolved local RVA symbol cache (zero network/dbghelp inside explorer.exe),
// and per-user recovery storage (%LOCALAPPDATA%\TaskbarGroupExtension\recovery\session-state.ini).

#include "MinHook.h"
#include "standalone/local_recovery.h"
#include "standalone/symbol_resolver.h"

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

struct WH_FIND_SYMBOL_OPTIONS {
    std::size_t optionsSize;
    PCWSTR symbolServer;
    BOOL noServer;
};

struct WH_FIND_SYMBOL {
    void* address;
    PCWSTR symbol;
    PCWSTR symbolDecorated;
};

struct StandaloneSymbolSearch {
    std::vector<std::pair<std::wstring, void*>> entries;
    std::size_t cursor{};
};

inline bool g_tgx_minhook_initialized = false;

inline bool TgxEnsureMinHookInitialized() {
    if (g_tgx_minhook_initialized) {
        return true;
    }
    const MH_STATUS st = MH_Initialize();
    if (st == MH_OK || st == MH_ERROR_ALREADY_INITIALIZED) {
        g_tgx_minhook_initialized = true;
        return true;
    }
    return false;
}

inline void TgxShutdownMinHook() {
    if (g_tgx_minhook_initialized) {
        MH_DisableHook(MH_ALL_HOOKS);
        MH_Uninitialize();
        g_tgx_minhook_initialized = false;
    }
}

inline BOOL Wh_SetFunctionHook(void* targetFunction, void* hookFunction, void** originalFunction) {
    if (!targetFunction || !hookFunction || !TgxEnsureMinHookInitialized()) {
        return FALSE;
    }
    if (MH_CreateHook(targetFunction, hookFunction, originalFunction) != MH_OK) {
        return FALSE;
    }
    return MH_QueueEnableHook(targetFunction) == MH_OK ? TRUE : FALSE;
}

inline BOOL Wh_ApplyHookOperations() {
    if (!g_tgx_minhook_initialized) {
        return FALSE;
    }
    return MH_ApplyQueued() == MH_OK ? TRUE : FALSE;
}

inline HANDLE Wh_FindFirstSymbol(HMODULE hModule, const WH_FIND_SYMBOL_OPTIONS*, WH_FIND_SYMBOL* findData) {
    if (!hModule || !findData) {
        return nullptr;
    }
    // Read TimeDateStamp & SizeOfImage from mapped PE header inside explorer.exe.
    const auto* base = reinterpret_cast<const std::uint8_t*>(hModule);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) {
        return nullptr;
    }
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
        return nullptr;
    }

    const auto cache_dir = taskbar_group::standalone::ResolveSymbolCacheDirectory();
    if (!cache_dir) {
        return nullptr;
    }
    const auto table = taskbar_group::standalone::LoadCachedTaskbarSymbols(
        nt->FileHeader.TimeDateStamp, nt->OptionalHeader.SizeOfImage, *cache_dir);
    if (!table || table->rvas.empty()) {
        return nullptr;
    }

    auto search = std::make_unique<StandaloneSymbolSearch>();
    search->entries.reserve(table->rvas.size());
    for (const auto& [name, rva] : table->rvas) {
        std::wstring wide(name.begin(), name.end());
        void* addr = reinterpret_cast<void*>(const_cast<std::uint8_t*>(base + rva));
        search->entries.emplace_back(std::move(wide), addr);
    }
    search->cursor = 1;
    findData->address = search->entries[0].second;
    findData->symbol = search->entries[0].first.c_str();
    findData->symbolDecorated = search->entries[0].first.c_str();
    return reinterpret_cast<HANDLE>(search.release());
}

inline BOOL Wh_FindNextSymbol(HANDLE symSearch, WH_FIND_SYMBOL* findData) {
    if (!symSearch || !findData) {
        return FALSE;
    }
    auto* search = reinterpret_cast<StandaloneSymbolSearch*>(symSearch);
    if (search->cursor >= search->entries.size()) {
        return FALSE;
    }
    const auto& item = search->entries[search->cursor++];
    findData->address = item.second;
    findData->symbol = item.first.c_str();
    findData->symbolDecorated = item.first.c_str();
    return TRUE;
}

inline void Wh_FindCloseSymbol(HANDLE symSearch) {
    delete reinterpret_cast<StandaloneSymbolSearch*>(symSearch);
}

inline std::size_t Wh_GetStringValue(PCWSTR valueName, PWSTR stringBuffer, std::size_t bufferChars) {
    return taskbar_group::standalone::ReadRecoveryStorageString(valueName, stringBuffer, bufferChars);
}

inline BOOL Wh_SetStringValue(PCWSTR valueName, PCWSTR value) {
    return taskbar_group::standalone::WriteRecoveryStorageString(valueName, value) ? TRUE : FALSE;
}

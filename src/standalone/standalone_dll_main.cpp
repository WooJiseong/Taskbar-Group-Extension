// Standalone Windhawk-free entry point for TaskbarGroupExtension.dll.
// Reuses 100% of the verified Taskbar Group Extension native adapter & UI modules
// via MinHook + local pre-resolved symbol cache + clean FreeLibraryAndExitThread detach.

#define TGX_STANDALONE 1
#include "standalone/platform_shim.h"

// Include the shared taskbar extension implementation directly under TGX_STANDALONE.
#include "../../tools/windhawk/taskbar-group-extension.wh.cpp"

namespace {

HMODULE g_standalone_module = nullptr;
HANDLE g_lifecycle_thread = nullptr;
HANDLE g_stop_event = nullptr;

DWORD WINAPI StandaloneLifecycleThread(void*) {
    wchar_t stop_name[96]{};
    std::swprintf(stop_name, std::size(stop_name),
        L"Local\\TaskbarGroupExtensionStop-%lu", GetCurrentProcessId());
    g_stop_event = CreateEventW(nullptr, TRUE, FALSE, stop_name);

    const BOOL init_ok = Wh_ModInit();
    if (init_ok) {
        Wh_ApplyHookOperations();
        Wh_ModAfterInit();
        OutputDebugStringA("TGExt-Standalone: initialized and active");
        if (g_stop_event) {
            WaitForSingleObject(g_stop_event, INFINITE);
        }
        OutputDebugStringA("TGExt-Standalone: stop requested; restoring native taskbar");
        Wh_ModBeforeUninit();
        TgxShutdownMinHook();
    } else {
        OutputDebugStringA("TGExt-Standalone: init declined (fail-closed Native-only)");
        TgxShutdownMinHook();
    }

    if (g_stop_event) {
        CloseHandle(g_stop_event);
        g_stop_event = nullptr;
    }
    const HMODULE self = g_standalone_module;
    g_standalone_module = nullptr;
    if (self) {
        FreeLibraryAndExitThread(self, 0);
    }
    return 0;
}

}  // namespace

extern "C" BOOL WINAPI DllMain(HMODULE hinstDLL, DWORD fdwReason, LPVOID) {
    if (fdwReason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hinstDLL);
        // LoadLibraryW owns refcount=1; FreeLibraryAndExitThread releases it cleanly on stop/decline.
        g_standalone_module = hinstDLL;
        g_lifecycle_thread = CreateThread(nullptr, 0, StandaloneLifecycleThread, nullptr, 0, nullptr);
        if (!g_lifecycle_thread) {
            g_standalone_module = nullptr;
            return FALSE;
        }
        CloseHandle(g_lifecycle_thread);
        g_lifecycle_thread = nullptr;
    }
    return TRUE;
}

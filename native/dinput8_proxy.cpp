// ============================================================================
// Unified Multi-Plugin Zero-Dependency dinput8.dll Proxy Loader for Far Cry 6
// (v1.1 Steam + Ubisoft Connect Compatible)
//
// Why dinput8.dll instead of version.dll?
//   - On Steam, steamclient64.dll statically imports VERSION.dll, causing
//     Windows Loader to preload C:\Windows\System32\version.dll before
//     FC_m64d3d12.dll loads Far Cry 6\bin\version.dll (silently bypassing it).
//   - FC_m64d3d12.dll (both bin\ and bin_plus\) statically imports
//     dinput8.dll!DirectInput8Create (called once at startup, 0 hot-path cost).
//   - NOT in Windows KnownDLLs; NOT statically imported by steamclient64.dll,
//     GameOverlayRenderer64.dll, overlay64.dll, or upc_r2_loader64.dll.
//   - Zero conflict with ReShade/RenoDX (dxgi.dll) or FC6 DLSS (amd_ags_x64.dll).
//   - Uses standard C++ x64 forwarding functions (NOT 6-byte naked jmp stubs)
//     so Steam/Ubisoft overlay inline detours never corrupt adjacent code.
//   - Uses InitOnceExecuteOnce outside DllMain to avoid Loader Lock deadlocks.
// ============================================================================

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <atomic>
#include <string>

namespace {

HMODULE g_selfModule = nullptr;
HMODULE g_realDinput8 = nullptr;
INIT_ONCE g_realInitOnce = INIT_ONCE_STATIC_INIT;
std::atomic<bool> g_loaderStarted{false};

using PFN_DirectInput8Create  = HRESULT (WINAPI*)(HINSTANCE, DWORD, const void*, void**, void*);
using PFN_DllCanUnloadNow     = HRESULT (WINAPI*)();
using PFN_DllGetClassObject   = HRESULT (WINAPI*)(const void*, const void*, void**);
using PFN_DllRegisterServer   = HRESULT (WINAPI*)();
using PFN_DllUnregisterServer = HRESULT (WINAPI*)();
using PFN_GetdfDIJoystick     = const void* (WINAPI*)();

PFN_DirectInput8Create  g_pfnDirectInput8Create  = nullptr;
PFN_DllCanUnloadNow     g_pfnDllCanUnloadNow     = nullptr;
PFN_DllGetClassObject   g_pfnDllGetClassObject   = nullptr;
PFN_DllRegisterServer   g_pfnDllRegisterServer   = nullptr;
PFN_DllUnregisterServer g_pfnDllUnregisterServer = nullptr;
PFN_GetdfDIJoystick     g_pfnGetdfDIJoystick     = nullptr;

BOOL CALLBACK InitRealDinput8Once(PINIT_ONCE, PVOID, PVOID*) {
    wchar_t sysDir[MAX_PATH]{};
    const UINT len = GetSystemDirectoryW(sysDir, MAX_PATH);
    if (len == 0 || len >= MAX_PATH - 16) {
        return FALSE;
    }

    std::wstring path(sysDir, len);
    if (!path.empty() && path.back() != L'\\') {
        path.push_back(L'\\');
    }
    path += L"dinput8.dll";

    g_realDinput8 = LoadLibraryW(path.c_str());
    if (!g_realDinput8) {
        return FALSE;
    }

    g_pfnDirectInput8Create  = reinterpret_cast<PFN_DirectInput8Create>(GetProcAddress(g_realDinput8, "DirectInput8Create"));
    g_pfnDllCanUnloadNow     = reinterpret_cast<PFN_DllCanUnloadNow>(GetProcAddress(g_realDinput8, "DllCanUnloadNow"));
    g_pfnDllGetClassObject   = reinterpret_cast<PFN_DllGetClassObject>(GetProcAddress(g_realDinput8, "DllGetClassObject"));
    g_pfnDllRegisterServer   = reinterpret_cast<PFN_DllRegisterServer>(GetProcAddress(g_realDinput8, "DllRegisterServer"));
    g_pfnDllUnregisterServer = reinterpret_cast<PFN_DllUnregisterServer>(GetProcAddress(g_realDinput8, "DllUnregisterServer"));
    g_pfnGetdfDIJoystick     = reinterpret_cast<PFN_GetdfDIJoystick>(GetProcAddress(g_realDinput8, "GetdfDIJoystick"));

    return TRUE;
}

bool EnsureRealDinput8Loaded() {
    return InitOnceExecuteOnce(&g_realInitOnce, InitRealDinput8Once, nullptr, nullptr) != FALSE &&
           g_realDinput8 != nullptr;
}

std::string WideToUtf8(const std::wstring& ws) {
    if (ws.empty()) return {};
    const int needed = WideCharToMultiByte(CP_UTF8, 0, ws.data(), static_cast<int>(ws.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return {};
    std::string out(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, ws.data(), static_cast<int>(ws.size()), out.data(), needed, nullptr, nullptr);
    return out;
}

std::wstring GetModulePathW(HMODULE hMod) {
    wchar_t buf[MAX_PATH * 4]{};
    const DWORD n = GetModuleFileNameW(hMod, buf, static_cast<DWORD>(sizeof(buf) / sizeof(buf[0])));
    if (n == 0 || n >= sizeof(buf) / sizeof(buf[0])) {
        return {};
    }
    return std::wstring(buf, n);
}

bool FileExistsW(const std::wstring& path) {
    const DWORD attrs = GetFileAttributesW(path.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

uint64_t GetFileSizeBytesW(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA fad{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fad)) {
        return 0;
    }
    return (static_cast<uint64_t>(fad.nFileSizeHigh) << 32) | static_cast<uint64_t>(fad.nFileSizeLow);
}

void LoadPluginSlot(FILE* logFile, const char* slotLabel, const std::wstring& dir, const wchar_t* const* names, size_t count) {
    for (size_t i = 0; i < count; ++i) {
        HMODULE hExisting = GetModuleHandleW(names[i]);
        if (hExisting != nullptr) {
            if (logFile) {
                std::fprintf(logFile, "[%s] ALREADY_LOADED: %s (base=0x%llX)\n",
                    slotLabel,
                    WideToUtf8(names[i]).c_str(),
                    static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(hExisting)));
                std::fflush(logFile);
            }
            return;
        }
    }

    for (size_t i = 0; i < count; ++i) {
        const std::wstring candidate = dir + L"\\" + names[i];
        if (FileExistsW(candidate)) {
            SetLastError(0);
            HMODULE hLoaded = LoadLibraryW(candidate.c_str());
            const DWORD err = GetLastError();
            if (logFile) {
                if (hLoaded) {
                    std::fprintf(logFile, "[%s] LOADED OK: %s (base=0x%llX, size=%llu B)\n",
                        slotLabel,
                        WideToUtf8(candidate).c_str(),
                        static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(hLoaded)),
                        static_cast<unsigned long long>(GetFileSizeBytesW(candidate)));
                } else {
                    std::fprintf(logFile, "[%s] LOAD_FAILED: %s (err=%lu)\n",
                        slotLabel,
                        WideToUtf8(candidate).c_str(),
                        err);
                }
                std::fflush(logFile);
            }
            return;
        }
    }

    if (logFile) {
        std::fprintf(logFile, "[%s] NOT_PRESENT\n", slotLabel);
        std::fflush(logFile);
    }
}

DWORD WINAPI ModLoaderThreadProc(LPVOID) {
    const std::wstring selfPath = GetModulePathW(g_selfModule);
    if (selfPath.empty()) {
        return 0;
    }
    const size_t slash = selfPath.find_last_of(L"\\/");
    const std::wstring dir = (slash == std::wstring::npos) ? L"." : selfPath.substr(0, slash);

    // One-shot cold-path diagnostic log written strictly once at process startup (0 hot-path I/O)
    const std::wstring logPath = dir + L"\\fc6_mod_loader.log";
    FILE* logFile = _wfopen(logPath.c_str(), L"wb");
    if (logFile) {
        SYSTEMTIME st{};
        GetLocalTime(&st);
        const std::wstring exePath = GetModulePathW(nullptr);
        std::fprintf(logFile, "====================================================================\n");
        std::fprintf(logFile, "FC6 Mod Loader v1.1 (Steam + Ubisoft Connect Multi-Plugin dinput8.dll Proxy)\n");
        std::fprintf(logFile, "Time: %04u-%02u-%02u %02u:%02u:%02u.%03u\n",
            st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
        std::fprintf(logFile, "PID: %lu\n", GetCurrentProcessId());
        std::fprintf(logFile, "EXE: %s\n", WideToUtf8(exePath).c_str());
        std::fprintf(logFile, "ProxyDir: %s\n", WideToUtf8(dir).c_str());

        HMODULE hGame = GetModuleHandleW(L"FC_m64d3d12.dll");
        if (hGame) {
            const std::wstring gamePath = GetModulePathW(hGame);
            std::fprintf(logFile, "FC_m64d3d12.dll: LOADED (base=0x%llX, size=%llu B, path=%s)\n",
                static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(hGame)),
                static_cast<unsigned long long>(GetFileSizeBytesW(gamePath)),
                WideToUtf8(gamePath).c_str());
        } else {
            std::fprintf(logFile, "FC_m64d3d12.dll: NOT_YET_LOADED\n");
        }
        std::fflush(logFile);
    }

    // Slot 1: Peek & The Jump-Drop Aim
    const wchar_t* peekNames[] = {
        L"peek_jump_drop_aim.dll",
        L"peek_jump_drop_aim.addon64",
        L"fc6_tactical_movement.addon64",
    };
    LoadPluginSlot(logFile, "Slot1:PeekJumpDropAim", dir, peekNames, sizeof(peekNames) / sizeof(peekNames[0]));

    // Slot 2: Supremo Overhaul Native
    const wchar_t* supremoNames[] = {
        L"fc6_supremo_overhaul.dll",
    };
    LoadPluginSlot(logFile, "Slot2:SupremoOverhaul", dir, supremoNames, sizeof(supremoNames) / sizeof(supremoNames[0]));

    if (logFile) {
        std::fprintf(logFile, "Loader thread finished (0 resident threads).\n");
        std::fclose(logFile);
    }
    return 0;
}

} // namespace

// Standard C++ x64 forwarding exports (safe with Steam/Ubisoft overlay inline hooks)
extern "C" {

HRESULT WINAPI Proxy_DirectInput8Create(HINSTANCE hinst, DWORD dwVersion, const void* riidltf, void** ppvOut, void* punkOuter) {
    if (!EnsureRealDinput8Loaded() || !g_pfnDirectInput8Create) {
        return static_cast<HRESULT>(0x80004005L); // E_FAIL
    }
    return g_pfnDirectInput8Create(hinst, dwVersion, riidltf, ppvOut, punkOuter);
}

HRESULT WINAPI Proxy_DllCanUnloadNow() {
    if (!EnsureRealDinput8Loaded() || !g_pfnDllCanUnloadNow) {
        return S_FALSE;
    }
    return g_pfnDllCanUnloadNow();
}

HRESULT WINAPI Proxy_DllGetClassObject(const void* rclsid, const void* riid, void** ppv) {
    if (!EnsureRealDinput8Loaded() || !g_pfnDllGetClassObject) {
        return static_cast<HRESULT>(0x80040111L); // CLASS_E_CLASSNOTAVAILABLE
    }
    return g_pfnDllGetClassObject(rclsid, riid, ppv);
}

HRESULT WINAPI Proxy_DllRegisterServer() {
    if (!EnsureRealDinput8Loaded() || !g_pfnDllRegisterServer) {
        return static_cast<HRESULT>(0x80004005L); // E_FAIL
    }
    return g_pfnDllRegisterServer();
}

HRESULT WINAPI Proxy_DllUnregisterServer() {
    if (!EnsureRealDinput8Loaded() || !g_pfnDllUnregisterServer) {
        return static_cast<HRESULT>(0x80004005L); // E_FAIL
    }
    return g_pfnDllUnregisterServer();
}

const void* WINAPI Proxy_GetdfDIJoystick() {
    if (!EnsureRealDinput8Loaded() || !g_pfnGetdfDIJoystick) {
        return nullptr;
    }
    return g_pfnGetdfDIJoystick();
}

} // extern "C"

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID) {
    if (fdwReason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hinstDLL);
        g_selfModule = hinstDLL;

        // Never call LoadLibraryW inside DllMain (avoids Loader Lock deadlocks).
        // Pin this module and kick off a one-shot background loader thread.
        if (!g_loaderStarted.exchange(true)) {
            HMODULE hPinned = nullptr;
            GetModuleHandleExW(
                GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                reinterpret_cast<LPCWSTR>(&ModLoaderThreadProc),
                &hPinned);

            HANDLE hThread = CreateThread(nullptr, 0, ModLoaderThreadProc, nullptr, 0, nullptr);
            if (hThread) {
                CloseHandle(hThread);
            }
        }
    }
    return TRUE;
}

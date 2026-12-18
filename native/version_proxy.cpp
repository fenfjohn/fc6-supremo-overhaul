// ============================================================================
// Multi-Plugin Zero-Dependency version.dll Proxy Loader for Far Cry 6
//
// Why version.dll?
//   - Imported directly by FC_m64d3d12.dll, NOT in Windows KnownDLLs
//   - Zero dependency on xmkos FC6 DLSS (amd_ags_x64.dll)
//   - Zero dependency on ReShade / RenoDX (dxgi.dll)
//   - 100% compatible alongside FC6 DLSS, ReShade, RenoDX, and all .a3 mods
//   - Independently loads BOTH:
//       1) Peek & The Jump-Drop Aim (peek_jump_drop_aim.dll / .addon64)
//       2) Supremo Overhaul Native (fc6_supremo_overhaul.dll)
//     whenever present in the same folder (Far Cry 6\bin\), without double-loading.
// ============================================================================

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdint>
#include <atomic>
#include <string>

namespace {

HMODULE g_selfModule = nullptr;
HMODULE g_realVersion = nullptr;
std::atomic<bool> g_loaderStarted{false};

extern "C" {
void* g_pfn_GetFileVersionInfoA        = nullptr;
void* g_pfn_GetFileVersionInfoByHandle = nullptr;
void* g_pfn_GetFileVersionInfoExA      = nullptr;
void* g_pfn_GetFileVersionInfoExW      = nullptr;
void* g_pfn_GetFileVersionInfoSizeA    = nullptr;
void* g_pfn_GetFileVersionInfoSizeExA  = nullptr;
void* g_pfn_GetFileVersionInfoSizeExW  = nullptr;
void* g_pfn_GetFileVersionInfoSizeW    = nullptr;
void* g_pfn_GetFileVersionInfoW        = nullptr;
void* g_pfn_VerFindFileA               = nullptr;
void* g_pfn_VerFindFileW               = nullptr;
void* g_pfn_VerInstallFileA            = nullptr;
void* g_pfn_VerInstallFileW            = nullptr;
void* g_pfn_VerLanguageNameA           = nullptr;
void* g_pfn_VerLanguageNameW           = nullptr;
void* g_pfn_VerQueryValueA             = nullptr;
void* g_pfn_VerQueryValueW             = nullptr;
}

bool InitRealVersionDll() {
    if (g_realVersion) return true;

    wchar_t sysDir[MAX_PATH]{};
    UINT len = GetSystemDirectoryW(sysDir, MAX_PATH);
    if (len == 0 || len >= MAX_PATH - 16) {
        return false;
    }

    std::wstring path(sysDir, len);
    if (!path.empty() && path.back() != L'\\') {
        path.push_back(L'\\');
    }
    path += L"version.dll";

    g_realVersion = LoadLibraryW(path.c_str());
    if (!g_realVersion) {
        return false;
    }

#define RESOLVE_VER(name) \
    g_pfn_##name = reinterpret_cast<void*>(GetProcAddress(g_realVersion, #name))

    RESOLVE_VER(GetFileVersionInfoA);
    RESOLVE_VER(GetFileVersionInfoByHandle);
    RESOLVE_VER(GetFileVersionInfoExA);
    RESOLVE_VER(GetFileVersionInfoExW);
    RESOLVE_VER(GetFileVersionInfoSizeA);
    RESOLVE_VER(GetFileVersionInfoSizeExA);
    RESOLVE_VER(GetFileVersionInfoSizeExW);
    RESOLVE_VER(GetFileVersionInfoSizeW);
    RESOLVE_VER(GetFileVersionInfoW);
    RESOLVE_VER(VerFindFileA);
    RESOLVE_VER(VerFindFileW);
    RESOLVE_VER(VerInstallFileA);
    RESOLVE_VER(VerInstallFileW);
    RESOLVE_VER(VerLanguageNameA);
    RESOLVE_VER(VerLanguageNameW);
    RESOLVE_VER(VerQueryValueA);
    RESOLVE_VER(VerQueryValueW);

#undef RESOLVE_VER
    return true;
}

bool FileExistsW(const std::wstring& path) {
    const DWORD attrs = GetFileAttributesW(path.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

void LoadPluginSlot(const std::wstring& dir, const wchar_t* const* names, size_t count) {
    for (size_t i = 0; i < count; ++i) {
        if (GetModuleHandleW(names[i]) != nullptr) {
            return;
        }
    }
    for (size_t i = 0; i < count; ++i) {
        std::wstring candidate = dir + L"\\" + names[i];
        if (FileExistsW(candidate)) {
            LoadLibraryW(candidate.c_str());
            return;
        }
    }
}

DWORD WINAPI ModLoaderThreadProc(LPVOID) {
    wchar_t selfPath[MAX_PATH]{};
    DWORD n = GetModuleFileNameW(g_selfModule, selfPath, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) {
        return 0;
    }
    std::wstring full(selfPath, n);
    size_t slash = full.find_last_of(L"\\/");
    std::wstring dir = (slash == std::wstring::npos) ? L"." : full.substr(0, slash);

    // Slot 1: Peek & The Jump-Drop Aim
    const wchar_t* peekNames[] = {
        L"peek_jump_drop_aim.dll",
        L"peek_jump_drop_aim.addon64",
        L"fc6_tactical_movement.addon64",
    };
    LoadPluginSlot(dir, peekNames, sizeof(peekNames) / sizeof(peekNames[0]));

    // Slot 2: Supremo Overhaul Native
    const wchar_t* supremoNames[] = {
        L"fc6_supremo_overhaul.dll",
    };
    LoadPluginSlot(dir, supremoNames, sizeof(supremoNames) / sizeof(supremoNames[0]));

    return 0;
}

} // namespace

#define DEFINE_PROXY_STUB(name) \
    extern "C" __attribute__((naked)) void Proxy_##name() { \
        __asm__ volatile("jmp *g_pfn_" #name "(%rip)"); \
    }

DEFINE_PROXY_STUB(GetFileVersionInfoA)
DEFINE_PROXY_STUB(GetFileVersionInfoByHandle)
DEFINE_PROXY_STUB(GetFileVersionInfoExA)
DEFINE_PROXY_STUB(GetFileVersionInfoExW)
DEFINE_PROXY_STUB(GetFileVersionInfoSizeA)
DEFINE_PROXY_STUB(GetFileVersionInfoSizeExA)
DEFINE_PROXY_STUB(GetFileVersionInfoSizeExW)
DEFINE_PROXY_STUB(GetFileVersionInfoSizeW)
DEFINE_PROXY_STUB(GetFileVersionInfoW)
DEFINE_PROXY_STUB(VerFindFileA)
DEFINE_PROXY_STUB(VerFindFileW)
DEFINE_PROXY_STUB(VerInstallFileA)
DEFINE_PROXY_STUB(VerInstallFileW)
DEFINE_PROXY_STUB(VerLanguageNameA)
DEFINE_PROXY_STUB(VerLanguageNameW)
DEFINE_PROXY_STUB(VerQueryValueA)
DEFINE_PROXY_STUB(VerQueryValueW)

#undef DEFINE_PROXY_STUB

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID) {
    if (fdwReason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hinstDLL);
        g_selfModule = hinstDLL;

        if (!InitRealVersionDll()) {
            return FALSE;
        }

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

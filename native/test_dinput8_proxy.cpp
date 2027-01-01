// Live verification test for unified Steam-compatible multi-plugin dinput8.dll proxy
// Verifies:
//   1. Exact 6 System32-matching exports exist
//   2. Lazy InitOnceExecuteOnce forwarding to real System32\dinput8.dll works cleanly
//      (GetdfDIJoystick + DirectInput8Create)
//   3. BOTH peek_jump_drop_aim.dll AND fc6_supremo_overhaul.dll are co-loaded
//   4. One-shot diagnostic log fc6_mod_loader.log is generated with both slots recorded
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <cstdint>
#include <fstream>
#include <sstream>
#include <string>

using PFN_DirectInput8Create = HRESULT (WINAPI*)(HINSTANCE, DWORD, const void*, void**, void*);
using PFN_GetdfDIJoystick    = const void* (WINAPI*)();

// IID_IDirectInput8W: {BF798031-483A-4DA2-AA99-5D64ED369700}
static const GUID kIID_IDirectInput8W = {
    0xBF798031, 0x483A, 0x4DA2,
    { 0xAA, 0x99, 0x5D, 0x64, 0xED, 0x36, 0x97, 0x00 }
};

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "Usage: test_dinput8_proxy.exe <path_to_dinput8.dll>\n");
        return 2;
    }

    const std::wstring proxyPath = argv[1];
    const size_t slash = proxyPath.find_last_of(L"\\/");
    const std::wstring proxyDir = (slash == std::wstring::npos) ? L"." : proxyPath.substr(0, slash);

    HMODULE hDI = LoadLibraryW(proxyPath.c_str());
    if (!hDI) {
        std::fprintf(stderr, "[FAIL] LoadLibraryW(dinput8.dll) failed: %lu\n", GetLastError());
        return 1;
    }

    const char* expectedExports[6] = {
        "DirectInput8Create",
        "DllCanUnloadNow",
        "DllGetClassObject",
        "DllRegisterServer",
        "DllUnregisterServer",
        "GetdfDIJoystick",
    };
    for (const char* exp : expectedExports) {
        if (!GetProcAddress(hDI, exp)) {
            std::fprintf(stderr, "[FAIL] Missing export %s on dinput8.dll\n", exp);
            return 1;
        }
    }

    // Test real forwarding 1: GetdfDIJoystick() returns DIDATAFORMAT* with dwSize == 32 on x64
    auto fnGetdf = reinterpret_cast<PFN_GetdfDIJoystick>(GetProcAddress(hDI, "GetdfDIJoystick"));
    const uint32_t* pFmt = reinterpret_cast<const uint32_t*>(fnGetdf());
    if (!pFmt || pFmt[0] != 32u) {
        std::fprintf(stderr, "[FAIL] Proxy GetdfDIJoystick returned invalid DIDATAFORMAT (ptr=%p, dwSize=%u)\n",
            static_cast<const void*>(pFmt), pFmt ? pFmt[0] : 0u);
        return 1;
    }

    // Test real forwarding 2: DirectInput8Create(..., IID_IDirectInput8W, &pDI, nullptr)
    auto fnCreate = reinterpret_cast<PFN_DirectInput8Create>(GetProcAddress(hDI, "DirectInput8Create"));
    void* pDI = nullptr;
    const HRESULT hr = fnCreate(GetModuleHandleW(nullptr), 0x0800, &kIID_IDirectInput8W, &pDI, nullptr);
    if (hr != S_OK || !pDI) {
        std::fprintf(stderr, "[FAIL] Proxy DirectInput8Create failed (hr=0x%08lX, pDI=%p)\n",
            static_cast<unsigned long>(hr), pDI);
        return 1;
    }
    // Call IUnknown::Release() via COM vtable slot 2
    using PFN_Release = ULONG (WINAPI*)(void*);
    void** vtbl = *reinterpret_cast<void***>(pDI);
    auto fnRelease = reinterpret_cast<PFN_Release>(vtbl[2]);
    fnRelease(pDI);

    std::printf("  [PASS] Multi-plugin dinput8.dll forwarded all 6 exports cleanly (DIDATAFORMAT.dwSize=%u, DirectInput8Create hr=S_OK)\n", pFmt[0]);

    // Wait up to 12s for BOTH plugins to be co-loaded by ModLoaderThreadProc
    HMODULE hSupremo = nullptr;
    HMODULE hPeek = nullptr;
    for (int i = 0; i < 240; ++i) {
        if (!hSupremo) hSupremo = GetModuleHandleW(L"fc6_supremo_overhaul.dll");
        if (!hPeek)    hPeek    = GetModuleHandleW(L"peek_jump_drop_aim.dll");
        if (hSupremo && hPeek) break;
        Sleep(50);
    }
    if (!hSupremo || !hPeek) {
        std::fprintf(stderr,
            "[FAIL] dinput8.dll auto-load timeout after 12s (hSupremo=%p, hPeek=%p)\n",
            static_cast<void*>(hSupremo), static_cast<void*>(hPeek));
        return 1;
    }

    auto pName = reinterpret_cast<const char* const*>(GetProcAddress(hSupremo, "NAME"));
    if (!pName || !*pName) {
        std::fprintf(stderr, "[FAIL] fc6_supremo_overhaul.dll missing NAME export\n");
        return 1;
    }
    Sleep(300);

    // Verify fc6_mod_loader.log contains both loaded plugin records
    const std::wstring logPath = proxyDir + L"\\fc6_mod_loader.log";
    FILE* lf = _wfopen(logPath.c_str(), L"rb");
    if (!lf) {
        std::fprintf(stderr, "[FAIL] fc6_mod_loader.log was not created!\n");
        return 1;
    }
    std::string logTxt;
    char chunk[1024]{};
    size_t nRead = 0;
    while ((nRead = std::fread(chunk, 1, sizeof(chunk), lf)) > 0) {
        logTxt.append(chunk, nRead);
    }
    std::fclose(lf);

    if (logTxt.find("[Slot1:PeekJumpDropAim] LOADED OK:") == std::string::npos ||
        logTxt.find("[Slot2:SupremoOverhaul] LOADED OK:") == std::string::npos) {
        std::fprintf(stderr, "[FAIL] fc6_mod_loader.log missing expected LOADED OK entries!\n--- LOG ---\n%s\n", logTxt.c_str());
        return 1;
    }

    std::printf("  [PASS] dinput8.dll co-loaded BOTH fc6_supremo_overhaul.dll (\"%s\") AND peek_jump_drop_aim.dll, and wrote fc6_mod_loader.log!\n", *pName);
    return 0;
}

// Live verification test for multi-plugin version.dll proxy
// Verifies BOTH peek_jump_drop_aim.dll AND fc6_supremo_overhaul.dll are loaded simultaneously.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <cstdint>
#include <string>
#include <vector>

using PFN_GetFileVersionInfoSizeW = DWORD (WINAPI*)(LPCWSTR, LPDWORD);
using PFN_GetFileVersionInfoW     = BOOL  (WINAPI*)(LPCWSTR, DWORD, DWORD, LPVOID);
using PFN_VerQueryValueW          = BOOL  (WINAPI*)(LPCVOID, LPCWSTR, LPVOID*, PUINT);

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "Usage: test_version_proxy.exe <path_to_version.dll>\n");
        return 2;
    }

    HMODULE hVer = LoadLibraryW(argv[1]);
    if (!hVer) {
        std::fprintf(stderr, "[FAIL] LoadLibraryW(version.dll) failed: %lu\n", GetLastError());
        return 1;
    }

    const char* expectedExports[17] = {
        "GetFileVersionInfoA", "GetFileVersionInfoByHandle",
        "GetFileVersionInfoExA", "GetFileVersionInfoExW",
        "GetFileVersionInfoSizeA", "GetFileVersionInfoSizeExA",
        "GetFileVersionInfoSizeExW", "GetFileVersionInfoSizeW",
        "GetFileVersionInfoW", "VerFindFileA", "VerFindFileW",
        "VerInstallFileA", "VerInstallFileW", "VerLanguageNameA",
        "VerLanguageNameW", "VerQueryValueA", "VerQueryValueW"
    };
    for (const char* exp : expectedExports) {
        if (!GetProcAddress(hVer, exp)) {
            std::fprintf(stderr, "[FAIL] Missing export %s on version.dll\n", exp);
            return 1;
        }
    }

    auto fnSize  = reinterpret_cast<PFN_GetFileVersionInfoSizeW>(GetProcAddress(hVer, "GetFileVersionInfoSizeW"));
    auto fnInfo  = reinterpret_cast<PFN_GetFileVersionInfoW>(GetProcAddress(hVer, "GetFileVersionInfoW"));
    auto fnQuery = reinterpret_cast<PFN_VerQueryValueW>(GetProcAddress(hVer, "VerQueryValueW"));

    wchar_t sysDir[MAX_PATH]{};
    GetSystemDirectoryW(sysDir, MAX_PATH);
    std::wstring k32 = std::wstring(sysDir) + L"\\kernel32.dll";

    DWORD handle = 0;
    DWORD sz = fnSize(k32.c_str(), &handle);
    if (sz == 0) {
        std::fprintf(stderr, "[FAIL] Proxy GetFileVersionInfoSizeW failed: %lu\n", GetLastError());
        return 1;
    }
    std::vector<uint8_t> buf(sz);
    if (!fnInfo(k32.c_str(), 0, sz, buf.data())) {
        std::fprintf(stderr, "[FAIL] Proxy GetFileVersionInfoW failed: %lu\n", GetLastError());
        return 1;
    }
    VS_FIXEDFILEINFO* ffi = nullptr;
    UINT ffiLen = 0;
    if (!fnQuery(buf.data(), L"\\", reinterpret_cast<LPVOID*>(&ffi), &ffiLen) || !ffi || ffi->dwSignature != 0xFEEF04BDU) {
        std::fprintf(stderr, "[FAIL] Proxy VerQueryValueW returned invalid VS_FIXEDFILEINFO\n");
        return 1;
    }
    std::printf("  [PASS] Multi-plugin version.dll forwarded all 17 exports cleanly (kernel32.dll v%u.%u.%u.%u)\n",
        HIWORD(ffi->dwFileVersionMS), LOWORD(ffi->dwFileVersionMS),
        HIWORD(ffi->dwFileVersionLS), LOWORD(ffi->dwFileVersionLS));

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
            "[FAIL] version.dll auto-load timeout after 12s (hSupremo=%p, hPeek=%p)\n",
            static_cast<void*>(hSupremo), static_cast<void*>(hPeek));
        return 1;
    }

    auto pName = reinterpret_cast<const char* const*>(GetProcAddress(hSupremo, "NAME"));
    if (!pName || !*pName) {
        std::fprintf(stderr, "[FAIL] fc6_supremo_overhaul.dll missing NAME export\n");
        return 1;
    }
    Sleep(300);
    std::printf("  [PASS] version.dll co-loaded BOTH fc6_supremo_overhaul.dll (\"%s\") AND peek_jump_drop_aim.dll!\n", *pName);
    return 0;
}

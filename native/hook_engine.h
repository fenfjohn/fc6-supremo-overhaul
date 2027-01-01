#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <cstdio>

namespace hook {

// 14-byte x64 absolute indirect jump:
//   FF 25 00 00 00 00  jmp qword ptr [rip + 0]
//   <8-byte target address>
constexpr size_t kAbsJmpSize = 14;
constexpr size_t kMaxPrologue = 32;

struct HookEntry {
    const char* name = nullptr;
    uintptr_t targetAddr = 0;
    void* detourAddr = nullptr;
    uint8_t* trampoline = nullptr;
    size_t stolenLen = 0;
    uint8_t originalBytes[kMaxPrologue]{};
    bool installed = false;
};

inline bool IsReadableMemory(uintptr_t addr, size_t size = sizeof(uintptr_t)) {
    if (addr < 0x10000ULL || size == 0) return false;
    MEMORY_BASIC_INFORMATION mbi{};
    if (VirtualQuery(reinterpret_cast<const void*>(addr), &mbi, sizeof(mbi)) == 0) {
        return false;
    }
    if (mbi.State != MEM_COMMIT) return false;
    const DWORD badFlags = PAGE_NOACCESS | PAGE_GUARD;
    if ((mbi.Protect & badFlags) != 0) return false;
    const DWORD readableMask = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY |
                               PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    if ((mbi.Protect & readableMask) == 0) return false;
    const uintptr_t regionEnd = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
    return (addr + size) <= regionEnd && (addr + size) >= addr;
}

inline bool IsWritableMemory(uintptr_t addr, size_t size = sizeof(uintptr_t)) {
    if (addr < 0x10000ULL || size == 0) return false;
    MEMORY_BASIC_INFORMATION mbi{};
    if (VirtualQuery(reinterpret_cast<const void*>(addr), &mbi, sizeof(mbi)) == 0) {
        return false;
    }
    if (mbi.State != MEM_COMMIT) return false;
    const DWORD badFlags = PAGE_NOACCESS | PAGE_GUARD;
    if ((mbi.Protect & badFlags) != 0) return false;
    const DWORD writableMask = PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    if ((mbi.Protect & writableMask) == 0) return false;
    const uintptr_t regionEnd = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
    return (addr + size) <= regionEnd && (addr + size) >= addr;
}

template <typename T>
inline bool SafeRead(uintptr_t addr, T& out) {
    if (!IsReadableMemory(addr, sizeof(T))) return false;
    std::memcpy(&out, reinterpret_cast<const void*>(addr), sizeof(T));
    return true;
}

template <typename T>
inline bool SafeWrite(uintptr_t addr, const T& val) {
    if (!IsWritableMemory(addr, sizeof(T))) return false;
    std::memcpy(reinterpret_cast<void*>(addr), &val, sizeof(T));
    return true;
}

inline void WriteAbsJmp(uint8_t* dst, uintptr_t target) {
    dst[0] = 0xFF;
    dst[1] = 0x25;
    dst[2] = 0x00;
    dst[3] = 0x00;
    dst[4] = 0x00;
    dst[5] = 0x00;
    std::memcpy(dst + 6, &target, sizeof(uintptr_t));
}

inline bool VerifyBytes(uintptr_t addr, const uint8_t* expected, size_t len) {
    if (!addr || !expected || len == 0 || !IsReadableMemory(addr, len)) return false;
    return std::memcmp(reinterpret_cast<const void*>(addr), expected, len) == 0;
}

// Install a position-independent x64 trampoline hook (stolen bytes must contain zero RIP-relative ops).
inline bool Install(
    HookEntry& entry,
    const char* name,
    uintptr_t targetAddr,
    const uint8_t* expectedPrologue,
    size_t stolenLen,
    void* detourAddr,
    void** outOriginalFn,
    char* errBuf = nullptr,
    size_t errBufSize = 0)
{
    entry.name = name;
    entry.targetAddr = targetAddr;
    entry.detourAddr = detourAddr;
    entry.stolenLen = stolenLen;
    entry.installed = false;

    if (!targetAddr || !detourAddr || !outOriginalFn || stolenLen < kAbsJmpSize || stolenLen > kMaxPrologue) {
        if (errBuf && errBufSize) std::snprintf(errBuf, errBufSize, "invalid parameters (stolenLen=%zu)", stolenLen);
        return false;
    }

    if (expectedPrologue && !VerifyBytes(targetAddr, expectedPrologue, stolenLen)) {
        if (errBuf && errBufSize) {
            const auto* actual = reinterpret_cast<const uint8_t*>(targetAddr);
            std::snprintf(
                errBuf, errBufSize,
                "prologue mismatch at 0x%llX (actual: %02X %02X %02X %02X %02X %02X %02X %02X)",
                static_cast<unsigned long long>(targetAddr),
                actual[0], actual[1], actual[2], actual[3], actual[4], actual[5], actual[6], actual[7]);
        }
        return false;
    }

    std::memcpy(entry.originalBytes, reinterpret_cast<const void*>(targetAddr), stolenLen);

    auto* tramp = static_cast<uint8_t*>(
        VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!tramp) {
        if (errBuf && errBufSize) std::snprintf(errBuf, errBufSize, "VirtualAlloc failed (err=%lu)", GetLastError());
        return false;
    }

    std::memcpy(tramp, entry.originalBytes, stolenLen);
    WriteAbsJmp(tramp + stolenLen, targetAddr + stolenLen);
    FlushInstructionCache(GetCurrentProcess(), tramp, 64);

    DWORD oldProt = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(targetAddr), stolenLen, PAGE_EXECUTE_READWRITE, &oldProt)) {
        VirtualFree(tramp, 0, MEM_RELEASE);
        if (errBuf && errBufSize) std::snprintf(errBuf, errBufSize, "VirtualProtect failed (err=%lu)", GetLastError());
        return false;
    }

    auto* targetPtr = reinterpret_cast<uint8_t*>(targetAddr);
    WriteAbsJmp(targetPtr, reinterpret_cast<uintptr_t>(detourAddr));
    for (size_t i = kAbsJmpSize; i < stolenLen; ++i) {
        targetPtr[i] = 0x90;
    }

    DWORD dummyProt = 0;
    VirtualProtect(reinterpret_cast<void*>(targetAddr), stolenLen, oldProt, &dummyProt);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(targetAddr), stolenLen);

    entry.trampoline = tramp;
    entry.installed = true;
    *outOriginalFn = static_cast<void*>(tramp);
    return true;
}

// Install an x64 trampoline hook when the stolen prologue contains ONE `48 8B 05 <disp32>` (`mov rax, [rip+disp32]`)
// instruction at byte offset `prefixLen`, optionally followed by `suffixLen` RIP-free bytes.
// Translates `mov rax, [rip+disp32]` (7B) inside the trampoline to `mov rax, abs64; mov rax, [rax]` (13B).
inline bool InstallWithRipMovRax(
    HookEntry& entry,
    const char* name,
    uintptr_t targetAddr,
    const uint8_t* expectedPrologue,
    size_t prefixLen,
    size_t suffixLen,
    uintptr_t expectedRipTarget,
    void* detourAddr,
    void** outOriginalFn,
    char* errBuf = nullptr,
    size_t errBufSize = 0)
{
    const size_t stolenLen = prefixLen + 7 + suffixLen;
    entry.name = name;
    entry.targetAddr = targetAddr;
    entry.detourAddr = detourAddr;
    entry.stolenLen = stolenLen;
    entry.installed = false;

    if (!targetAddr || !detourAddr || !outOriginalFn || stolenLen < kAbsJmpSize || stolenLen > kMaxPrologue) {
        if (errBuf && errBufSize) std::snprintf(errBuf, errBufSize, "invalid parameters (stolenLen=%zu)", stolenLen);
        return false;
    }

    if (expectedPrologue) {
        const bool readable = IsReadableMemory(targetAddr, stolenLen);
        const bool prefixOk = readable &&
            std::memcmp(reinterpret_cast<const void*>(targetAddr), expectedPrologue, prefixLen + 3) == 0;
        const bool suffixOk = readable && (suffixLen == 0 ||
            std::memcmp(
                reinterpret_cast<const void*>(targetAddr + prefixLen + 7),
                expectedPrologue + prefixLen + 7,
                suffixLen) == 0);
        if (!prefixOk || !suffixOk) {
            if (errBuf && errBufSize) {
                const auto* actual = reinterpret_cast<const uint8_t*>(targetAddr);
                std::snprintf(
                    errBuf, errBufSize,
                    "prologue mismatch (disp32-masked) at 0x%llX (actual: %02X %02X %02X %02X %02X %02X %02X %02X)",
                    static_cast<unsigned long long>(targetAddr),
                    actual[0], actual[1], actual[2], actual[3], actual[4], actual[5], actual[6], actual[7]);
            }
            return false;
        }
    }

    std::memcpy(entry.originalBytes, reinterpret_cast<const void*>(targetAddr), stolenLen);

    if (entry.originalBytes[prefixLen] != 0x48 ||
        entry.originalBytes[prefixLen + 1] != 0x8B ||
        entry.originalBytes[prefixLen + 2] != 0x05) {
        if (errBuf && errBufSize) {
            std::snprintf(errBuf, errBufSize, "expected `48 8B 05` at prefixLen=%zu", prefixLen);
        }
        return false;
    }

    int32_t disp32 = 0;
    std::memcpy(&disp32, entry.originalBytes + prefixLen + 3, sizeof(int32_t));
    const uintptr_t ripTarget = static_cast<uintptr_t>(
        static_cast<intptr_t>(targetAddr + prefixLen + 7) + static_cast<intptr_t>(disp32));
    if (expectedRipTarget != 0 && ripTarget != expectedRipTarget) {
        if (errBuf && errBufSize) {
            std::snprintf(errBuf, errBufSize,
                "unexpected RIP target 0x%llX (expected 0x%llX)",
                static_cast<unsigned long long>(ripTarget),
                static_cast<unsigned long long>(expectedRipTarget));
        }
        return false;
    }

    auto* tramp = static_cast<uint8_t*>(
        VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!tramp) {
        if (errBuf && errBufSize) std::snprintf(errBuf, errBufSize, "VirtualAlloc failed (err=%lu)", GetLastError());
        return false;
    }

    size_t pos = 0;
    if (prefixLen > 0) {
        std::memcpy(tramp + pos, entry.originalBytes, prefixLen);
        pos += prefixLen;
    }
    // 48 B8 <abs64> : mov rax, ripTarget
    tramp[pos++] = 0x48;
    tramp[pos++] = 0xB8;
    std::memcpy(tramp + pos, &ripTarget, sizeof(uintptr_t));
    pos += sizeof(uintptr_t);
    // 48 8B 00 : mov rax, [rax]
    tramp[pos++] = 0x48;
    tramp[pos++] = 0x8B;
    tramp[pos++] = 0x00;

    if (suffixLen > 0) {
        std::memcpy(tramp + pos, entry.originalBytes + prefixLen + 7, suffixLen);
        pos += suffixLen;
    }

    WriteAbsJmp(tramp + pos, targetAddr + stolenLen);
    FlushInstructionCache(GetCurrentProcess(), tramp, 64);

    DWORD oldProt = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(targetAddr), stolenLen, PAGE_EXECUTE_READWRITE, &oldProt)) {
        VirtualFree(tramp, 0, MEM_RELEASE);
        if (errBuf && errBufSize) std::snprintf(errBuf, errBufSize, "VirtualProtect failed (err=%lu)", GetLastError());
        return false;
    }

    auto* targetPtr = reinterpret_cast<uint8_t*>(targetAddr);
    WriteAbsJmp(targetPtr, reinterpret_cast<uintptr_t>(detourAddr));
    for (size_t i = kAbsJmpSize; i < stolenLen; ++i) {
        targetPtr[i] = 0x90;
    }

    DWORD dummyProt = 0;
    VirtualProtect(reinterpret_cast<void*>(targetAddr), stolenLen, oldProt, &dummyProt);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(targetAddr), stolenLen);

    entry.trampoline = tramp;
    entry.installed = true;
    *outOriginalFn = static_cast<void*>(tramp);
    return true;
}

inline void Uninstall(HookEntry& entry) {
    if (!entry.installed || !entry.targetAddr || entry.stolenLen == 0) return;

    DWORD oldProt = 0;
    if (VirtualProtect(reinterpret_cast<void*>(entry.targetAddr), entry.stolenLen, PAGE_EXECUTE_READWRITE, &oldProt)) {
        std::memcpy(reinterpret_cast<void*>(entry.targetAddr), entry.originalBytes, entry.stolenLen);
        DWORD dummyProt = 0;
        VirtualProtect(reinterpret_cast<void*>(entry.targetAddr), entry.stolenLen, oldProt, &dummyProt);
        FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(entry.targetAddr), entry.stolenLen);
    }

    if (entry.trampoline) {
        VirtualFree(entry.trampoline, 0, MEM_RELEASE);
        entry.trampoline = nullptr;
    }
    entry.installed = false;
}

} // namespace hook

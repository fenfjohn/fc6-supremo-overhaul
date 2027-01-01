#pragma once

// ============================================================================
// Cross-Build Dynamic Symbol Resolver for Far Cry 6 (FC_m64d3d12.dll)
//
// Cold-path initialization utility (ZERO runtime / hot-path overhead):
//   - Fast Path (exact build, e.g. Ubisoft Connect 0x6824D119):
//       Verifies masked signature directly at hintRva in < 1 ms total.
//   - Cross-Build Path (e.g. Steam 0x644BBD74 or any TU6 recompile):
//       Selects the main game code section (immune to Denuvo randomized PE
//       section names) and scans readable MBI chunks for a strictly unique
//       (matchCount == 1) intra-function masked AOB, then resolves CALL/JMP
//       rel32, RIP-relative globals, CState vbtables, and vtable slots.
//   - Fail-Closed:
//       Returns 0 on 0 matches, >=2 duplicate matches, or failed cross-checks.
// ============================================================================

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdint>
#include <cstring>

namespace symres {

struct ModuleCodeView {
    uintptr_t moduleBase  = 0;
    size_t    imageSize   = 0;
    uintptr_t codeStart   = 0;
    size_t    codeSize    = 0;
    uintptr_t codeSecVa   = 0;
    uint32_t  codeSecChar = 0;
    uint32_t  peTimestamp = 0;
    char      codeSecName[9]{};
};

struct DirectSig {
    const char*    name;
    uintptr_t      hintRva;
    const uint8_t* pat;
    const uint8_t* mask;
    size_t         len;
};

struct CallXrefSig {
    const char*    name;
    uintptr_t      callerHintRva;
    const uint8_t* callerPat;
    const uint8_t* callerMask;
    size_t         callerLen;
    size_t         callOpOff;
    uintptr_t      targetHintRva;
    const uint8_t* targetPat;
    const uint8_t* targetMask;
    size_t         targetLen;
};

struct RipXrefSig {
    const char*    name;
    uintptr_t      refHintRva;
    const uint8_t* pat;
    const uint8_t* mask;
    size_t         len;
    size_t         dispOff;
    size_t         nextOff;
    uintptr_t      targetHintRva;
};

struct CStateVbSig {
    const char*    name;
    uintptr_t      tailHintRva;
    const uint8_t* pat;
    const uint8_t* mask;
    size_t         len;
    intptr_t       deltaToVbLea;
    uintptr_t      targetHintRva;
};

inline bool IsMbiReadable(const MEMORY_BASIC_INFORMATION& mbi) {
    if (mbi.State != MEM_COMMIT) return false;
    const DWORD badFlags = PAGE_NOACCESS | PAGE_GUARD;
    if ((mbi.Protect & badFlags) != 0) return false;
    const DWORD readableMask = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY |
                               PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    return (mbi.Protect & readableMask) != 0;
}

inline bool IsReadableRange(uintptr_t addr, size_t size) {
    if (addr < 0x10000ULL || size == 0) return false;
    const uintptr_t end = addr + size;
    if (end < addr) return false;

    uintptr_t cur = addr;
    while (cur < end) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (VirtualQuery(reinterpret_cast<const void*>(cur), &mbi, sizeof(mbi)) == 0) {
            return false;
        }
        if (!IsMbiReadable(mbi)) return false;
        const uintptr_t regionEnd = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
        if (regionEnd <= cur) return false;
        cur = regionEnd;
    }
    return true;
}

inline bool HasAnyReadablePage(uintptr_t addr, size_t size) {
    if (addr < 0x10000ULL || size == 0) return false;
    const uintptr_t end = addr + size;
    if (end < addr) return false;

    uintptr_t cur = addr;
    while (cur < end) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (VirtualQuery(reinterpret_cast<const void*>(cur), &mbi, sizeof(mbi)) == 0) {
            return false;
        }
        if (IsMbiReadable(mbi)) return true;
        const uintptr_t regionEnd = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
        if (regionEnd <= cur) return false;
        cur = regionEnd;
    }
    return false;
}

inline bool SelectMainCodeSection(
    const IMAGE_SECTION_HEADER* sec,
    WORD numSections,
    size_t imageSize,
    size_t& outIdx,
    size_t& outSize)
{
    outIdx = 0;
    outSize = 0;
    if (!sec || numSections == 0 || imageSize == 0) return false;

    constexpr size_t kLargeCodeMin = 0x1000000; // 16 MB
    constexpr size_t kSmallCodeMin = 0x100000;  // 1 MB

    bool foundTier[4] = { false, false, false, false };
    size_t tierIdx[4] = { 0, 0, 0, 0 };
    size_t tierSz[4]  = { 0, 0, 0, 0 };

    for (WORD i = 0; i < numSections; ++i) {
        const size_t va = sec[i].VirtualAddress;
        size_t sz = (sec[i].Misc.VirtualSize != 0) ? sec[i].Misc.VirtualSize : sec[i].SizeOfRawData;
        if (va >= imageSize || sz == 0) continue;
        if (va + sz > imageSize) sz = imageSize - va;

        const DWORD ch = sec[i].Characteristics;
        const bool isExec = (ch & IMAGE_SCN_MEM_EXECUTE) != 0;
        const bool isWrite = (ch & IMAGE_SCN_MEM_WRITE) != 0;

        char secName[9]{};
        std::memcpy(secName, sec[i].Name, 8);

        // Priority 1: Executable section at VA == 0x1000 >= 16 MB (immune to Denuvo name shuffle & RX/RWX)
        if (!foundTier[0] && isExec && va == 0x1000 && sz >= kLargeCodeMin) {
            foundTier[0] = true;
            tierIdx[0] = i;
            tierSz[0] = sz;
            break;
        }
        // Priority 2: Pure RX (non-writable) section >= 16 MB (avoids 380 MB RWX Denuvo VM .xdata)
        if (!foundTier[1] && isExec && !isWrite && sz >= kLargeCodeMin) {
            foundTier[1] = true;
            tierIdx[1] = i;
            tierSz[1] = sz;
        }
        // Priority 3: Exact .debug$P name match >= 1 MB (legacy fallback)
        if (!foundTier[2] && std::strcmp(secName, ".debug$P") == 0 && sz >= kSmallCodeMin) {
            foundTier[2] = true;
            tierIdx[2] = i;
            tierSz[2] = sz;
        }
        // Priority 4: First executable section >= 1 MB
        if (!foundTier[3] && isExec && sz >= kSmallCodeMin) {
            foundTier[3] = true;
            tierIdx[3] = i;
            tierSz[3] = sz;
        }
    }

    for (int t = 0; t < 4; ++t) {
        if (foundTier[t]) {
            outIdx = tierIdx[t];
            outSize = tierSz[t];
            return true;
        }
    }
    return false;
}

inline bool InitModuleCodeView(HMODULE hMod, ModuleCodeView& out) {
    out = ModuleCodeView{};
    if (!hMod) return false;

    const uintptr_t base = reinterpret_cast<uintptr_t>(hMod);
    if (!IsReadableRange(base, 0x1000)) return false;

    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0 || dos->e_lfanew >= 0x1000) {
        return false;
    }

    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + static_cast<uintptr_t>(dos->e_lfanew));
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
        return false;
    }

    const size_t imageSize = nt->OptionalHeader.SizeOfImage;
    const uint32_t ts = nt->FileHeader.TimeDateStamp;
    const WORD numSections = nt->FileHeader.NumberOfSections;
    const auto* sec = IMAGE_FIRST_SECTION(nt);
    if (!IsReadableRange(reinterpret_cast<uintptr_t>(sec), static_cast<size_t>(numSections) * sizeof(IMAGE_SECTION_HEADER))) {
        return false;
    }

    size_t chosenIdx = 0;
    size_t chosenSize = 0;
    if (!SelectMainCodeSection(sec, numSections, imageSize, chosenIdx, chosenSize)) {
        return false;
    }

    const size_t va = sec[chosenIdx].VirtualAddress;
    const uintptr_t codeStart = base + va;
    if (!HasAnyReadablePage(codeStart, chosenSize)) {
        return false;
    }

    out.moduleBase  = base;
    out.imageSize   = imageSize;
    out.codeStart   = codeStart;
    out.codeSize    = chosenSize;
    out.codeSecVa   = va;
    out.codeSecChar = sec[chosenIdx].Characteristics;
    out.peTimestamp = ts;
    std::memcpy(out.codeSecName, sec[chosenIdx].Name, 8);
    out.codeSecName[8] = '\0';
    return true;
}

inline bool VerifyMaskedBytes(uintptr_t addr, const uint8_t* pat, const uint8_t* mask, size_t len) {
    if (!addr || !pat || !mask || len == 0) return false;
    if (!IsReadableRange(addr, len)) return false;
    const auto* mem = reinterpret_cast<const uint8_t*>(addr);
    for (size_t i = 0; i < len; ++i) {
        if (mask[i] != 0 && mem[i] != pat[i]) {
            return false;
        }
    }
    return true;
}

inline bool VerifyMaskedBytesUnchecked(const uint8_t* mem, const uint8_t* pat, const uint8_t* mask, size_t len) {
    for (size_t i = 0; i < len; ++i) {
        if (mask[i] != 0 && mem[i] != pat[i]) {
            return false;
        }
    }
    return true;
}

inline bool InCodeRange(const ModuleCodeView& view, uintptr_t addr, size_t len = 1) {
    if (!view.codeStart || view.codeSize == 0 || addr < view.codeStart) return false;
    const uintptr_t codeEnd = view.codeStart + view.codeSize;
    return addr <= codeEnd && (codeEnd - addr) >= len;
}

inline bool InModuleRange(const ModuleCodeView& view, uintptr_t addr, size_t len = 1) {
    if (!view.moduleBase || view.imageSize == 0 || addr < view.moduleBase) return false;
    const uintptr_t modEnd = view.moduleBase + view.imageSize;
    return addr <= modEnd && (modEnd - addr) >= len;
}

inline uintptr_t FindUniquePattern(
    const ModuleCodeView& view,
    uintptr_t hintRva,
    const uint8_t* pat,
    const uint8_t* mask,
    size_t len,
    size_t* outMatchCount = nullptr,
    bool* outUsedFastPath = nullptr)
{
    if (outMatchCount) *outMatchCount = 0;
    if (outUsedFastPath) *outUsedFastPath = false;
    if (!pat || !mask || len == 0 || view.codeSize < len) return 0;

    // Fast path: exact hintRva (Ubisoft Connect 0x6824D119 / bin_plus = zero full-section scan)
    if (hintRva != 0) {
        const uintptr_t hintAddr = view.moduleBase + hintRva;
        if (InCodeRange(view, hintAddr, len) && VerifyMaskedBytes(hintAddr, pat, mask, len)) {
            if (outMatchCount) *outMatchCount = 1;
            if (outUsedFastPath) *outUsedFastPath = true;
            return hintAddr;
        }
    }

    // Locate first contiguous 4-byte solid anchor for fast scanning
    size_t anchorOff = len;
    for (size_t i = 0; i + 4 <= len; ++i) {
        if (mask[i] != 0 && mask[i + 1] != 0 && mask[i + 2] != 0 && mask[i + 3] != 0) {
            anchorOff = i;
            break;
        }
    }

    const uintptr_t codeEnd = view.codeStart + view.codeSize;
    if (codeEnd < view.codeStart) return 0;

    size_t matches = 0;
    uintptr_t foundAddr = 0;

    uint32_t anchorVal = 0;
    if (anchorOff < len) {
        std::memcpy(&anchorVal, pat + anchorOff, sizeof(uint32_t));
    }
    size_t firstFixed = len;
    if (anchorOff >= len) {
        for (size_t i = 0; i < len; ++i) {
            if (mask[i] != 0) {
                firstFixed = i;
                break;
            }
        }
        if (firstFixed >= len) return 0;
    }
    const uint8_t b0 = (anchorOff >= len) ? pat[firstFixed] : 0;

    auto scanSpan = [&](uintptr_t spanStart, uintptr_t spanEnd) {
        if (spanEnd <= spanStart || (spanEnd - spanStart) < len) return;
        const auto* basePtr = reinterpret_cast<const uint8_t*>(spanStart);
        const size_t maxOff = (spanEnd - spanStart) - len;
        if (anchorOff < len) {
            for (size_t off = 0; off <= maxOff; ++off) {
                uint32_t curVal = 0;
                std::memcpy(&curVal, basePtr + off + anchorOff, sizeof(uint32_t));
                if (curVal != anchorVal) continue;
                if (VerifyMaskedBytesUnchecked(basePtr + off, pat, mask, len)) {
                    ++matches;
                    foundAddr = spanStart + off;
                    if (matches >= 2) return;
                }
            }
        } else {
            for (size_t off = 0; off <= maxOff; ++off) {
                if (basePtr[off + firstFixed] != b0) continue;
                if (VerifyMaskedBytesUnchecked(basePtr + off, pat, mask, len)) {
                    ++matches;
                    foundAddr = spanStart + off;
                    if (matches >= 2) return;
                }
            }
        }
    };

    uintptr_t cur = view.codeStart;
    uintptr_t spanStart = 0;
    uintptr_t spanEnd = 0;
    while (cur < codeEnd && matches < 2) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (VirtualQuery(reinterpret_cast<const void*>(cur), &mbi, sizeof(mbi)) == 0) {
            if (spanEnd > spanStart) {
                scanSpan(spanStart, spanEnd);
                spanStart = 0;
                spanEnd = 0;
            }
            break;
        }
        uintptr_t regionEnd = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
        if (regionEnd <= cur) break;
        if (regionEnd > codeEnd) regionEnd = codeEnd;

        if (IsMbiReadable(mbi)) {
            if (spanEnd == cur && spanStart != 0) {
                spanEnd = regionEnd;
            } else {
                if (spanEnd > spanStart) {
                    scanSpan(spanStart, spanEnd);
                    if (matches >= 2) break;
                }
                spanStart = cur;
                spanEnd = regionEnd;
            }
        } else {
            if (spanEnd > spanStart) {
                scanSpan(spanStart, spanEnd);
                spanStart = 0;
                spanEnd = 0;
                if (matches >= 2) break;
            }
        }
        cur = regionEnd;
    }
    if (matches < 2 && spanEnd > spanStart) {
        scanSpan(spanStart, spanEnd);
    }

    if (outMatchCount) *outMatchCount = matches;
    return (matches == 1) ? foundAddr : 0;
}

inline uintptr_t ResolveDirect(
    const ModuleCodeView& view,
    const DirectSig& sig,
    size_t* outMatchCount = nullptr,
    bool* outUsedFastPath = nullptr)
{
    return FindUniquePattern(view, sig.hintRva, sig.pat, sig.mask, sig.len, outMatchCount, outUsedFastPath);
}

inline uintptr_t ResolveCallTarget(
    const ModuleCodeView& view,
    const CallXrefSig& sig,
    size_t* outMatchCount = nullptr,
    bool* outUsedFastPath = nullptr)
{
    if (outMatchCount) *outMatchCount = 0;
    if (outUsedFastPath) *outUsedFastPath = false;
    if (sig.callOpOff + 5 > sig.callerLen) return 0;

    // Fast path: check exact targetHintRva first if target pattern is available
    if (sig.targetHintRva != 0 && sig.targetPat && sig.targetMask && sig.targetLen > 0) {
        const uintptr_t callerHint = view.moduleBase + sig.callerHintRva;
        const uintptr_t targetHint = view.moduleBase + sig.targetHintRva;
        if (InCodeRange(view, callerHint, sig.callerLen) &&
            VerifyMaskedBytes(callerHint, sig.callerPat, sig.callerMask, sig.callerLen)) {
            const auto* callSite = reinterpret_cast<const uint8_t*>(callerHint + sig.callOpOff);
            if (callSite[0] == 0xE8 || callSite[0] == 0xE9) {
                int32_t rel = 0;
                std::memcpy(&rel, callSite + 1, sizeof(int32_t));
                const uintptr_t resolved = static_cast<uintptr_t>(
                    static_cast<intptr_t>(callerHint + sig.callOpOff + 5) + static_cast<intptr_t>(rel));
                if (resolved == targetHint && InCodeRange(view, resolved, sig.targetLen) &&
                    VerifyMaskedBytes(resolved, sig.targetPat, sig.targetMask, sig.targetLen)) {
                    if (outMatchCount) *outMatchCount = 1;
                    if (outUsedFastPath) *outUsedFastPath = true;
                    return resolved;
                }
            }
        }
    }

    const uintptr_t callerSite = FindUniquePattern(
        view, sig.callerHintRva, sig.callerPat, sig.callerMask, sig.callerLen, outMatchCount, outUsedFastPath);
    if (!callerSite) return 0;

    const auto* callInstr = reinterpret_cast<const uint8_t*>(callerSite + sig.callOpOff);
    if (callInstr[0] != 0xE8 && callInstr[0] != 0xE9) {
        return 0;
    }

    int32_t rel = 0;
    std::memcpy(&rel, callInstr + 1, sizeof(int32_t));
    const uintptr_t target = static_cast<uintptr_t>(
        static_cast<intptr_t>(callerSite + sig.callOpOff + 5) + static_cast<intptr_t>(rel));

    const size_t minCheck = (sig.targetPat && sig.targetMask && sig.targetLen > 0) ? sig.targetLen : 1;
    if (!InCodeRange(view, target, minCheck)) return 0;

    if (sig.targetPat && sig.targetMask && sig.targetLen > 0) {
        if (!VerifyMaskedBytes(target, sig.targetPat, sig.targetMask, sig.targetLen)) {
            return 0;
        }
    }
    return target;
}

inline uintptr_t ResolveRipTarget(
    const ModuleCodeView& view,
    const RipXrefSig& sig,
    size_t* outMatchCount = nullptr,
    bool* outUsedFastPath = nullptr)
{
    if (sig.dispOff + 4 > sig.len || sig.nextOff > sig.len) return 0;
    const uintptr_t site = FindUniquePattern(
        view, sig.refHintRva, sig.pat, sig.mask, sig.len, outMatchCount, outUsedFastPath);
    if (!site) return 0;

    int32_t disp = 0;
    std::memcpy(&disp, reinterpret_cast<const void*>(site + sig.dispOff), sizeof(int32_t));
    const uintptr_t target = static_cast<uintptr_t>(
        static_cast<intptr_t>(site + sig.nextOff) + static_cast<intptr_t>(disp));
    if (!InModuleRange(view, target, sizeof(uintptr_t))) {
        return 0;
    }
    return target;
}

inline bool IsCStateVbLeaInstr(const ModuleCodeView& view, uintptr_t addr) {
    if (!InCodeRange(view, addr, 11)) return false;
    const auto* b = reinterpret_cast<const uint8_t*>(addr);
    // 48 8D 05 <disp32>    lea rax, [rip+disp32]
    // 48 89 41 20          mov [rcx+0x20], rax
    return b[0] == 0x48 && b[1] == 0x8D && b[2] == 0x05 &&
           b[7] == 0x48 && b[8] == 0x89 && b[9] == 0x41 && b[10] == 0x20;
}

inline uintptr_t ResolveCStateVbTable(
    const ModuleCodeView& view,
    const CStateVbSig& sig,
    size_t* outMatchCount = nullptr,
    bool* outUsedFastPath = nullptr)
{
    const uintptr_t tailAddr = FindUniquePattern(
        view, sig.tailHintRva, sig.pat, sig.mask, sig.len, outMatchCount, outUsedFastPath);
    if (!tailAddr) return 0;

    uintptr_t leaAddr = static_cast<uintptr_t>(static_cast<intptr_t>(tailAddr) + sig.deltaToVbLea);
    if (!IsCStateVbLeaInstr(view, leaAddr)) {
        // Fallback: walk enclosing function from .pdata via RtlLookupFunctionEntry
        DWORD64 imgBase = 0;
        PRUNTIME_FUNCTION rf = RtlLookupFunctionEntry(tailAddr, &imgBase, nullptr);
        if (!rf || imgBase == 0) return 0;
        const uintptr_t fnStart = static_cast<uintptr_t>(imgBase) + rf->BeginAddress;
        if (!InCodeRange(view, fnStart, 11) || fnStart >= tailAddr) return 0;
        leaAddr = 0;
        for (uintptr_t p = fnStart; p + 11 <= tailAddr; ++p) {
            if (IsCStateVbLeaInstr(view, p)) {
                leaAddr = p;
                break;
            }
        }
        if (!leaAddr) return 0;
    }

    int32_t disp = 0;
    std::memcpy(&disp, reinterpret_cast<const void*>(leaAddr + 3), sizeof(int32_t));
    const uintptr_t vb = static_cast<uintptr_t>(
        static_cast<intptr_t>(leaAddr + 7) + static_cast<intptr_t>(disp));
    if (!InModuleRange(view, vb, 8) || !IsReadableRange(vb, 8)) return 0;

    int32_t d0 = 0;
    int32_t d1 = 0;
    std::memcpy(&d0, reinterpret_cast<const void*>(vb), sizeof(int32_t));
    std::memcpy(&d1, reinterpret_cast<const void*>(vb + 4), sizeof(int32_t));
    if (d0 != 0 || d1 <= 0 || d1 >= 0x1000) return 0;

    return vb;
}

inline uintptr_t ResolveVtableSlot(
    const ModuleCodeView& view,
    uintptr_t vtableAddr,
    size_t slotIndex,
    const uint8_t* targetPat,
    const uint8_t* targetMask,
    size_t targetLen)
{
    const uintptr_t slotAddr = vtableAddr + slotIndex * sizeof(uintptr_t);
    if (!InModuleRange(view, slotAddr, sizeof(uintptr_t)) || !IsReadableRange(slotAddr, sizeof(uintptr_t))) {
        return 0;
    }
    uintptr_t fnPtr = 0;
    std::memcpy(&fnPtr, reinterpret_cast<const void*>(slotAddr), sizeof(uintptr_t));
    const size_t checkLen = (targetPat && targetMask && targetLen > 0) ? targetLen : 1;
    if (!InCodeRange(view, fnPtr, checkLen)) return 0;
    if (targetPat && targetMask && targetLen > 0) {
        if (!VerifyMaskedBytes(fnPtr, targetPat, targetMask, targetLen)) return 0;
    }
    return fnPtr;
}

} // namespace symres

#!/usr/bin/env python3
"""Generate strictly validated intra-function AOB signatures for fc6_supremo_overhaul."""

import bisect
import os
import re
import struct
import sys

PROJECT_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GAME_DIR = os.environ.get("FC6_GAME_DIR", os.path.abspath(os.path.join(PROJECT_ROOT, "..", "Far Cry 6")))

BIN_FC = os.path.join(GAME_DIR, "bin", "FC_m64d3d12.dll")
BIN_PLUS_FC = os.path.join(GAME_DIR, "bin_plus", "FC_m64d3d12.dll")
CPP_PATH = os.path.join(PROJECT_ROOT, "native", "supremo_overhaul.cpp")
OUT_HEADER = os.path.join(PROJECT_ROOT, "native", "fc6_signatures.h")


class PeImage:
    def __init__(self, path):
        self.path = path
        self.data = open(path, "rb").read()
        pe = struct.unpack_from("<I", self.data, 0x3C)[0]
        nsec = struct.unpack_from("<H", self.data, pe + 6)[0]
        opt = struct.unpack_from("<H", self.data, pe + 20)[0]
        self.img_base = struct.unpack_from("<Q", self.data, pe + 24 + 24)[0]
        self.timestamp = struct.unpack_from("<I", self.data, pe + 8)[0]
        self.secs = []
        for i in range(nsec):
            s = pe + 24 + opt + i * 40
            name = self.data[s : s + 8].rstrip(b"\0").decode("ascii", "ignore")
            vs, va, rs, rp = struct.unpack_from("<IIII", self.data, s + 8)
            self.secs.append((name, va, vs, rs, rp))
        self.code_va = self.secs[0][1]
        self.code_size = self.secs[0][3]
        self.code_raw = self.secs[0][4]
        self.code = self.data[self.code_raw : self.code_raw + self.code_size]

        exc_rva, exc_sz = struct.unpack_from("<II", self.data, pe + 24 + 112 + 3 * 8)
        eo = self.rva2off(exc_rva)
        self.pdata_starts = []
        self.pdata_ends = []
        for i in range(0, exc_sz, 12):
            b, e, _ = struct.unpack_from("<III", self.data, eo + i)
            if b == 0 and e == 0:
                break
            self.pdata_starts.append(b)
            self.pdata_ends.append(e)

    def rva2off(self, rva):
        for _, va, _, rs, rp in self.secs:
            if va <= rva < va + rs:
                return rp + (rva - va)
        return None

    def off2rva(self, off):
        for name, va, _, rs, rp in self.secs:
            if rp <= off < rp + rs:
                return va + (off - rp), name
        return None, None

    def find_func_bounds(self, rva):
        idx = bisect.bisect_right(self.pdata_starts, rva) - 1
        if idx >= 0 and self.pdata_starts[idx] <= rva < self.pdata_ends[idx]:
            return self.pdata_starts[idx], self.pdata_ends[idx]
        return None

    def func_end_rva(self, rva):
        fb = self.find_func_bounds(rva)
        if fb and fb[0] == rva:
            return fb[1]
        off = rva - self.code_va
        pos = off
        while pos - off < 128 and pos < len(self.code):
            if self.code[pos] == 0xCC:
                break
            d = decode_x64(self.code, pos)
            if not d:
                break
            ilen, _ = d
            op = self.code[pos]
            pos += ilen
            if op in (0xC3, 0xE9):
                break
        return self.code_va + pos


def decode_x64(buf, pos):
    start = pos
    n = len(buf)
    if pos >= n:
        return None
    p66 = False
    while pos < n and buf[pos] in (0xF0, 0xF2, 0xF3, 0x2E, 0x36, 0x3E, 0x26, 0x64, 0x65, 0x66, 0x67):
        if buf[pos] == 0x66:
            p66 = True
        pos += 1
    if pos >= n:
        return None
    rex = 0
    vex = False
    vex_mm = 0
    if buf[pos] in (0xC4, 0xC5):
        vex = True
        if buf[pos] == 0xC5:
            if pos + 2 >= n:
                return None
            vex_mm = 1
            pos += 2
        else:
            if pos + 3 >= n:
                return None
            vex_mm = buf[pos + 1] & 0x1F
            rex = 0x48 if (buf[pos + 2] & 0x80) else 0
            pos += 3
    elif 0x40 <= buf[pos] <= 0x4F:
        rex = buf[pos]
        pos += 1
    if pos >= n:
        return None
    rex_w = (rex & 0x08) != 0
    wc = []

    def parse_modrm(p):
        if p >= n:
            return None
        modrm = buf[p]
        p += 1
        mod = (modrm >> 6) & 3
        reg = (modrm >> 3) & 7
        rm = modrm & 7
        if mod != 3 and rm == 4:
            if p >= n:
                return None
            sib = buf[p]
            p += 1
            if mod == 0 and (sib & 7) == 5:
                p += 4
        if mod == 0 and rm == 5:
            wc.extend([p - start, p - start + 1, p - start + 2, p - start + 3])
            p += 4
        elif mod == 1:
            p += 1
        elif mod == 2:
            if p + 4 <= n:
                val = struct.unpack_from("<I", buf, p)[0]
                if 0x00020000 <= val < 0x08000000:
                    wc.extend([p - start, p - start + 1, p - start + 2, p - start + 3])
            p += 4
        return p, mod, reg, rm

    op = buf[pos]
    pos += 1
    if vex:
        res = parse_modrm(pos)
        if not res:
            return None
        pos = res[0]
        if vex_mm == 3 or (vex_mm == 1 and op in (0xC2, 0xC4, 0xC5, 0xC6, 0x70, 0x71, 0x72, 0x73)):
            pos += 1
        return (pos - start, wc) if pos <= n else None
    if op == 0x0F:
        if pos >= n:
            return None
        op2 = buf[pos]
        pos += 1
        if op2 in (0x38, 0x3A):
            if pos >= n:
                return None
            pos += 1
            res = parse_modrm(pos)
            if not res:
                return None
            pos = res[0]
            if op2 == 0x3A:
                pos += 1
            return (pos - start, wc) if pos <= n else None
        if 0x80 <= op2 <= 0x8F:
            wc.extend([pos - start, pos - start + 1, pos - start + 2, pos - start + 3])
            pos += 4
            return (pos - start, wc) if pos <= n else None
        if op2 in (0x05, 0x07, 0x0B, 0x31, 0xA2) or (0xC8 <= op2 <= 0xCF):
            return pos - start, wc
        res = parse_modrm(pos)
        if not res:
            return None
        pos = res[0]
        if op2 in (0x70, 0x71, 0x72, 0x73, 0xA4, 0xAC, 0xBA, 0xC2, 0xC4, 0xC5, 0xC6):
            pos += 1
        return (pos - start, wc) if pos <= n else None
    imm_sz = 2 if (p66 and not rex_w) else 4
    if op in (0x90, 0xC3, 0xC9, 0xCC, 0x98, 0x99, 0x9C, 0x9D, 0xFC, 0xFD, 0xF8, 0xF9, 0xA4, 0xA5, 0xAA, 0xAB, 0xA6, 0xA7) or (0x50 <= op <= 0x5F):
        return pos - start, wc
    if op in (0xEB, 0xE0, 0xE1, 0xE2, 0xE3) or (0x70 <= op <= 0x7F):
        pos += 1
        return (pos - start, wc) if pos <= n else None
    if op in (0xE8, 0xE9):
        wc.extend([pos - start, pos - start + 1, pos - start + 2, pos - start + 3])
        pos += 4
        return (pos - start, wc) if pos <= n else None
    if op == 0xC2:
        pos += 2
        return (pos - start, wc) if pos <= n else None
    if op in (0x6A, 0xA8, 0x04, 0x0C, 0x14, 0x1C, 0x24, 0x2C, 0x34, 0x3C) or (0xB0 <= op <= 0xB7):
        pos += 1
        return (pos - start, wc) if pos <= n else None
    if op in (0x68, 0xA9, 0x05, 0x0D, 0x15, 0x1D, 0x25, 0x2D, 0x35, 0x3D):
        pos += imm_sz
        return (pos - start, wc) if pos <= n else None
    if 0xB8 <= op <= 0xBF:
        pos += 8 if rex_w else (2 if p66 else 4)
        return (pos - start, wc) if pos <= n else None
    res = parse_modrm(pos)
    if not res:
        return None
    pos, _, reg, _ = res
    if op in (0x80, 0x83, 0xC0, 0xC1, 0xC6, 0x6B):
        pos += 1
    elif op in (0x81, 0xC7, 0x69):
        pos += imm_sz
    elif op == 0xF6 and reg in (0, 1):
        pos += 1
    elif op == 0xF7 and reg in (0, 1):
        pos += imm_sz
    return (pos - start, wc) if pos <= n else None


def find_all(code, pat, mask):
    best_s, best_l, cur_s, cur_l = 0, 0, 0, 0
    for i, m in enumerate(mask):
        if m:
            if cur_l == 0:
                cur_s = i
            cur_l += 1
            if cur_l > best_l:
                best_s, best_l = cur_s, cur_l
        else:
            cur_l = 0
    if best_l < 4:
        return []
    anchor = pat[best_s : best_s + best_l]
    plen = len(pat)
    hits = []
    idx = 0
    while True:
        f = code.find(anchor, idx)
        if f < 0:
            break
        base = f - best_s
        if base >= 0 and base + plen <= len(code):
            ok = True
            for i in range(plen):
                if mask[i] and code[base + i] != pat[i]:
                    ok = False
                    break
            if ok:
                hits.append(base)
                if len(hits) > 2:
                    break
        idx = f + 1
    return hits


def has_4_contiguous_solid(mask):
    run = 0
    for m in mask:
        run = run + 1 if m else 0
        if run >= 4:
            return True
    return False


def make_masked_prefix(pe, rva, target_len):
    end_rva = pe.func_end_rva(rva)
    limit = min(target_len, end_rva - rva)
    off = rva - pe.code_va
    pos = off
    pat = bytearray()
    mask = bytearray()
    while pos - off < limit and pos < len(pe.code):
        if pe.code[pos] == 0xCC:
            break
        d = decode_x64(pe.code, pos)
        if not d:
            break
        ilen, wc = d
        if pos + ilen - off > end_rva - rva:
            break
        wc_set = set(wc)
        for i in range(ilen):
            pat.append(pe.code[pos + i])
            mask.append(0 if i in wc_set else 1)
        pos += ilen
    return bytes(pat), bytes(mask)


def make_unique_direct(pe, pe_plus, rva, min_len=0, min_solid=18):
    end_rva = pe.func_end_rva(rva)
    max_len = min(220, end_rva - rva)
    off = rva - pe.code_va
    pos = off
    pat = bytearray()
    mask = bytearray()
    while pos - off < max_len and pos < len(pe.code):
        if pe.code[pos] == 0xCC:
            break
        d = decode_x64(pe.code, pos)
        if not d:
            break
        ilen, wc = d
        if pos + ilen - off > end_rva - rva:
            break
        wc_set = set(wc)
        for i in range(ilen):
            pat.append(pe.code[pos + i])
            mask.append(0 if i in wc_set else 1)
        pos += ilen
        if len(pat) >= min_len and sum(mask) >= min_solid and has_4_contiguous_solid(mask):
            h1 = find_all(pe.code, bytes(pat), bytes(mask))
            h2 = find_all(pe_plus.code, bytes(pat), bytes(mask))
            if len(h1) == 1 and len(h2) == 1 and pe.code_va + h1[0] == rva and pe_plus.code_va + h2[0] == rva:
                return bytes(pat), bytes(mask)
    return None


def make_unique_call_xref(pe, pe_plus, target_rva, target_min_len=12, min_solid=18):
    t_off = target_rva - pe.code_va
    is_denuvo_vm_thunk = False
    if 0 <= t_off and t_off + 5 <= len(pe.code) and pe.code[t_off] == 0xE9:
        jmp_rel = struct.unpack_from("<i", pe.code, t_off + 1)[0]
        jmp_tgt = (target_rva + 5 + jmp_rel) & 0xFFFFFFFF
        if not (pe.code_va <= jmp_tgt < pe.code_va + pe.code_size):
            is_denuvo_vm_thunk = True

    if is_denuvo_vm_thunk:
        tpat, tmask = b"", b""
    else:
        tpat, tmask = make_masked_prefix(pe, target_rva, max(target_min_len, 16))
        if len(tpat) == 0:
            raise RuntimeError(f"Empty target prefix for 0x{target_rva:X}")
        # Also ensure target_rva matches tpat on bin_plus
        t_off_p = target_rva - pe_plus.code_va
        for i in range(len(tpat)):
            if tmask[i] and pe_plus.code[t_off_p + i] != tpat[i]:
                raise RuntimeError(f"Target prefix mismatch on bin_plus for 0x{target_rva:X}")

    for m in re.finditer(rb"[\xe8\xe9]", pe.code):
        pos = m.start()
        if pos + 5 > len(pe.code):
            continue
        rel = struct.unpack_from("<i", pe.code, pos + 1)[0]
        tgt = (pe.code_va + pos + 5 + rel) & 0xFFFFFFFF
        if tgt != target_rva:
            continue
        irva = pe.code_va + pos
        fb = pe.find_func_bounds(irva)
        if not fb:
            continue
        fpos = fb[0] - pe.code_va
        fend = fb[1] - pe.code_va
        instrs = []
        tidx = -1
        while fpos < fend and fpos < len(pe.code):
            if pe.code[fpos] == 0xCC:
                break
            d = decode_x64(pe.code, fpos)
            if not d:
                break
            ilen, wc = d
            if fpos + ilen > fend:
                break
            if pe.code_va + fpos == irva:
                tidx = len(instrs)
            instrs.append((fpos, ilen, wc))
            fpos += ilen
        if tidx < 0:
            continue
        for span in (4, 6, 8, 10, 14, 18, 24, 32):
            lo = max(0, tidx - span // 2)
            hi = min(len(instrs), lo + span)
            lo = max(0, hi - span)
            pat = bytearray()
            mask = bytearray()
            for k in range(lo, hi):
                p0, ilen, wc = instrs[k]
                wc_set = set(wc)
                for j in range(ilen):
                    pat.append(pe.code[p0 + j])
                    mask.append(0 if j in wc_set else 1)
            if sum(mask) >= min_solid and has_4_contiguous_solid(mask):
                h1 = find_all(pe.code, bytes(pat), bytes(mask))
                h2 = find_all(pe_plus.code, bytes(pat), bytes(mask))
                srva = pe.code_va + instrs[lo][0]
                if len(h1) == 1 and len(h2) == 1 and pe.code_va + h1[0] == srva and pe_plus.code_va + h2[0] == srva:
                    call_op_off = irva - srva
                    # Verify resolved target on bin_plus
                    rel_p = struct.unpack_from("<i", pe_plus.code, h2[0] + call_op_off + 1)[0]
                    tgt_p = (pe_plus.code_va + h2[0] + call_op_off + 5 + rel_p) & 0xFFFFFFFF
                    if tgt_p == target_rva:
                        return srva, bytes(pat), bytes(mask), call_op_off, tpat, tmask
    raise RuntimeError(f"Could not find unique CALL/JMP xref for 0x{target_rva:X}")


def make_unique_rip_xref(pe, pe_plus, target_rva, min_solid=18, forced_instr_rva=None):
    pat_re = re.compile(rb"[\x48\x4c\x44\x41]?[\x8d\x8b\x89\x39\x3b\x01\x29\x85][\x05\x0d\x15\x1d\x25\x2d\x35\x3d]", re.DOTALL)
    for m in pat_re.finditer(pe.code):
        if forced_instr_rva is not None and (pe.code_va + m.start()) != forced_instr_rva:
            continue
        pos = m.end()
        if pos + 4 > len(pe.code):
            continue
        disp = struct.unpack_from("<i", pe.code, pos)[0]
        tgt = (pe.code_va + pos + 4 + disp) & 0xFFFFFFFF
        if tgt != target_rva:
            continue
        irva = pe.code_va + m.start()
        ilen_t = (pos + 4) - m.start()
        doff = pos - m.start()
        fb = pe.find_func_bounds(irva)
        if not fb:
            continue
        fpos = fb[0] - pe.code_va
        fend = fb[1] - pe.code_va
        instrs = []
        tidx = -1
        while fpos < fend and fpos < len(pe.code):
            if pe.code[fpos] == 0xCC:
                break
            d = decode_x64(pe.code, fpos)
            if not d:
                break
            ilen, wc = d
            if fpos + ilen > fend:
                break
            if pe.code_va + fpos == irva:
                tidx = len(instrs)
            instrs.append((fpos, ilen, wc))
            fpos += ilen
        if tidx < 0:
            continue
        for span in (4, 6, 8, 10, 14, 18, 24, 32):
            lo = max(0, tidx - span // 2)
            hi = min(len(instrs), lo + span)
            lo = max(0, hi - span)
            pat = bytearray()
            mask = bytearray()
            for k in range(lo, hi):
                p0, ilen, wc = instrs[k]
                wc_set = set(wc)
                for j in range(ilen):
                    pat.append(pe.code[p0 + j])
                    mask.append(0 if j in wc_set else 1)
            if sum(mask) >= min_solid and has_4_contiguous_solid(mask):
                h1 = find_all(pe.code, bytes(pat), bytes(mask))
                h2 = find_all(pe_plus.code, bytes(pat), bytes(mask))
                srva = pe.code_va + instrs[lo][0]
                if len(h1) == 1 and len(h2) == 1 and pe.code_va + h1[0] == srva and pe_plus.code_va + h2[0] == srva:
                    disp_off = (irva - srva) + doff
                    next_off = (irva - srva) + ilen_t
                    disp_p = struct.unpack_from("<i", pe_plus.code, h2[0] + disp_off)[0]
                    tgt_p = (pe_plus.code_va + h2[0] + next_off + disp_p) & 0xFFFFFFFF
                    if tgt_p == target_rva:
                        return srva, bytes(pat), bytes(mask), disp_off, next_off
    raise RuntimeError(f"Could not find unique RIP xref for 0x{target_rva:X}")


def fmt_bytes(bs):
    return ", ".join(f"0x{b:02X}" for b in bs)


def main():
    pe = PeImage(BIN_FC)
    pe_plus = PeImage(BIN_PLUS_FC)
    cpp = open(CPP_PATH, "r", encoding="utf-8").read()
    all_rvas = {n: int(v, 16) for n, v in re.findall(r"constexpr\s+uintptr_t\s+(kRva_\w+)\s*=\s*(0x[0-9a-fA-F]+);", cpp)}

    # Assert exact counts: 71 code functions + 10 globals = 81
    code_names = sorted(n for n, v in all_rvas.items() if pe.code_va <= v < pe.code_va + pe.code_size)
    global_names = sorted(n for n, v in all_rvas.items() if n not in code_names)
    assert len(code_names) == 71, f"Expected 71 code RVAs, got {len(code_names)}"
    assert len(global_names) == 10, f"Expected 10 global RVAs, got {len(global_names)}"

    # Minimum lengths for hook targets so the full stolen prologue is always covered
    hook_min_len = {
        "kRva_StartSuper": 17,
        "kRva_TryStartSuper": 16,
        "kRva_CanTriggerSuper": 17,
        "kRva_OnNetReplicatedSuperState": 16,
        "kRva_BP_Update": 16,
        "kRva_CanWaitForRevive": 16,
        "kRva_ManageDeathOrDown": 16,
        "kRva_HandleDamageStim": 16,
        "kRva_OnEnterSupremoState": 16,
        "kRva_IsTargetInDeepWaterOrSwimming": 16,
        "kRva_SetIsDead": 16,
        "kRva_ApplyDamage": 16,
        "kRva_HunterVision_v13": 20,
        "kRva_CRpgGearGrid_ValidateGridDesc": 24,
        "kRva_CRpgInventoryItem_Unpack": 19,
    }
    call_xref_set = {
        "kRva_CNetObjectRef_IsValid",
        "kRva_GetWpnCompFast",
        "kRva_GetInventoryFromBackpack",
        "kRva_GetPawn",
        "kRva_GetCounters",
        "kRva_DbRefLookup",
        "kRva_GetWpnCompType",
        "kRva_CastArtilleryStrat",
        "kRva_FreeTargetVec",
        "kRva_IsValidItemDescriptorRef",
        "kRva_IsLocalPlayerHandle",
    }
    vtable_set = {"kRva_Base_v10", "kRva_Firebomb_v13", "kRva_EMP_v13"}

    lines = [
        "#pragma once",
        "// Auto-generated by src/gen_signatures.py — DO NOT EDIT BY HAND.",
        "// Strictly intra-function (.pdata bounded, zero 0xCC padding) AOB signatures",
        f"// Dual-verified unique (count == 1) on bin (TS=0x{pe.timestamp:08X}) and bin_plus (TS=0x{pe_plus.timestamp:08X}).",
        "",
        '#include "symbol_resolver.h"',
        "",
        "namespace fc6sig {",
        "",
    ]

    direct_count = 0
    call_count = 0
    for nm in code_names:
        rva = all_rvas[nm]
        short = nm[len("kRva_") :]
        if nm in vtable_set:
            continue
        if nm in call_xref_set:
            tmin = 15 if nm == "kRva_IsLocalPlayerHandle" else 12
            srva, cpat, cmask, call_off, tpat, tmask = make_unique_call_xref(pe, pe_plus, rva, target_min_len=tmin)
            lines.append(f"static const uint8_t kCallPat_{short}[{len(cpat)}] = {{ {fmt_bytes(cpat)} }};")
            lines.append(f"static const uint8_t kCallMask_{short}[{len(cmask)}] = {{ {fmt_bytes(cmask)} }};")
            if len(tpat) > 0:
                lines.append(f"static const uint8_t kTgtPat_{short}[{len(tpat)}] = {{ {fmt_bytes(tpat)} }};")
                lines.append(f"static const uint8_t kTgtMask_{short}[{len(tmask)}] = {{ {fmt_bytes(tmask)} }};")
                lines.append(
                    f'static const symres::CallXrefSig kSigCall_{short} = {{ "{short}", 0x{srva:X}, '
                    f"kCallPat_{short}, kCallMask_{short}, {len(cpat)}, {call_off}, "
                    f"0x{rva:X}, kTgtPat_{short}, kTgtMask_{short}, {len(tpat)} }};"
                )
            else:
                lines.append(
                    f'static const symres::CallXrefSig kSigCall_{short} = {{ "{short}", 0x{srva:X}, '
                    f"kCallPat_{short}, kCallMask_{short}, {len(cpat)}, {call_off}, "
                    f"0x{rva:X}, nullptr, nullptr, 0 }};"
                )
            lines.append("")
            call_count += 1
        else:
            mlen = hook_min_len.get(nm, 0)
            res = make_unique_direct(pe, pe_plus, rva, min_len=mlen, min_solid=18)
            if res is None:
                raise RuntimeError(f"Direct signature failed for {nm} @ 0x{rva:X}")
            pat, mask = res
            lines.append(f"static const uint8_t kPat_{short}[{len(pat)}] = {{ {fmt_bytes(pat)} }};")
            lines.append(f"static const uint8_t kMask_{short}[{len(mask)}] = {{ {fmt_bytes(mask)} }};")
            lines.append(
                f'static const symres::DirectSig kSig_{short} = {{ "{short}", 0x{rva:X}, '
                f"kPat_{short}, kMask_{short}, {len(pat)} }};"
            )
            lines.append("")
            direct_count += 1

    # CSuperAbilityFirebomb vtable xref (for Base_v10 [slot 10] and Firebomb_v13 [slot 13], cross-checked with slot 4 & 12)
    q_v13 = struct.pack("<Q", pe.img_base + all_rvas["kRva_Firebomb_v13"])
    vt_off = pe.data.find(q_v13)
    assert vt_off >= 0, "Firebomb_v13 pointer not found in vtable"
    vt_slot13_rva, _ = pe.off2rva(vt_off)
    fb_vt_rva = vt_slot13_rva - 13 * 8
    assert struct.unpack_from("<Q", pe.data, pe.rva2off(fb_vt_rva + 10 * 8))[0] - pe.img_base == all_rvas["kRva_Base_v10"]
    assert struct.unpack_from("<Q", pe.data, pe.rva2off(fb_vt_rva + 4 * 8))[0] - pe.img_base == all_rvas["kRva_Firebomb_v4"]
    assert struct.unpack_from("<Q", pe.data, pe.rva2off(fb_vt_rva + 12 * 8))[0] - pe.img_base == all_rvas["kRva_Firebomb_v12"]

    vt_srva, vt_pat, vt_mask, vt_doff, vt_noff = make_unique_rip_xref(pe, pe_plus, fb_vt_rva)
    lines.append(f"static const uint8_t kPat_FirebombVtable[{len(vt_pat)}] = {{ {fmt_bytes(vt_pat)} }};")
    lines.append(f"static const uint8_t kMask_FirebombVtable[{len(vt_mask)}] = {{ {fmt_bytes(vt_mask)} }};")
    lines.append(
        f'static const symres::RipXrefSig kSigRip_FirebombVtable = {{ "FirebombVtable", 0x{vt_srva:X}, '
        f"kPat_FirebombVtable, kMask_FirebombVtable, {len(vt_pat)}, {vt_doff}, {vt_noff}, 0x{fb_vt_rva:X} }};"
    )
    lines.append("")

    # Target masked prologues for Firebomb vtable slots 10 (Base_v10) and 13 (Firebomb_v13)
    b10_pat, b10_mask = make_masked_prefix(pe, all_rvas["kRva_Base_v10"], 16)
    f13_pat, f13_mask = make_masked_prefix(pe, all_rvas["kRva_Firebomb_v13"], 12)
    assert len(f13_pat) == 12 and f13_pat[:8] == bytes([0x48, 0x81, 0xC1, 0x98, 0x00, 0x00, 0x00, 0xE9])
    lines.append(f"static const uint8_t kTgtPat_Base_v10[{len(b10_pat)}] = {{ {fmt_bytes(b10_pat)} }};")
    lines.append(f"static const uint8_t kTgtMask_Base_v10[{len(b10_mask)}] = {{ {fmt_bytes(b10_mask)} }};")
    lines.append(f"static const uint8_t kTgtPat_Firebomb_v13[{len(f13_pat)}] = {{ {fmt_bytes(f13_pat)} }};")
    lines.append(f"static const uint8_t kTgtMask_Firebomb_v13[{len(f13_mask)}] = {{ {fmt_bytes(f13_mask)} }};")
    lines.append("")

    # CSuperAbilityEMP vtable xref (for EMP_v13 [slot 13], cross-checked with slot 4, 10 & 12)
    q_ev13 = struct.pack("<Q", pe.img_base + all_rvas["kRva_EMP_v13"])
    evt_off = pe.data.find(q_ev13)
    assert evt_off >= 0, "EMP_v13 pointer not found in vtable"
    evt_slot13_rva, _ = pe.off2rva(evt_off)
    emp_vt_rva = evt_slot13_rva - 13 * 8
    assert struct.unpack_from("<Q", pe.data, pe.rva2off(emp_vt_rva + 10 * 8))[0] - pe.img_base == all_rvas["kRva_Base_v10"]
    assert struct.unpack_from("<Q", pe.data, pe.rva2off(emp_vt_rva + 4 * 8))[0] - pe.img_base == all_rvas["kRva_EMP_v4"]
    assert struct.unpack_from("<Q", pe.data, pe.rva2off(emp_vt_rva + 12 * 8))[0] - pe.img_base == all_rvas["kRva_EMP_v12"]

    evt_srva, evt_pat, evt_mask, evt_doff, evt_noff = make_unique_rip_xref(pe, pe_plus, emp_vt_rva)
    lines.append(f"static const uint8_t kPat_EmpVtable[{len(evt_pat)}] = {{ {fmt_bytes(evt_pat)} }};")
    lines.append(f"static const uint8_t kMask_EmpVtable[{len(evt_mask)}] = {{ {fmt_bytes(evt_mask)} }};")
    lines.append(
        f'static const symres::RipXrefSig kSigRip_EmpVtable = {{ "EmpVtable", 0x{evt_srva:X}, '
        f"kPat_EmpVtable, kMask_EmpVtable, {len(evt_pat)}, {evt_doff}, {evt_noff}, 0x{emp_vt_rva:X} }};"
    )
    lines.append("")

    e13_pat, e13_mask = make_masked_prefix(pe, all_rvas["kRva_EMP_v13"], 17)
    assert len(e13_pat) == 17 and e13_pat[:13] == bytes([0x48, 0x81, 0xC1, 0x98, 0x00, 0x00, 0x00, 0xBA, 0x0A, 0x00, 0x00, 0x00, 0xE9])
    lines.append(f"static const uint8_t kTgtPat_EMP_v13[{len(e13_pat)}] = {{ {fmt_bytes(e13_pat)} }};")
    lines.append(f"static const uint8_t kTgtMask_EMP_v13[{len(e13_mask)}] = {{ {fmt_bytes(e13_mask)} }};")
    lines.append("")

    # Globals: InvalidDbRef is extracted directly from StartSuper + 10 (verified against TryStartSuper & CanTriggerSuper);
    # remaining 9 globals use unique RIP-relative xrefs.
    rip_count = 0
    for nm in global_names:
        if nm == "kRva_Global_InvalidDbRef":
            continue
        rva = all_rvas[nm]
        short = nm[len("kRva_") :]
        srva, pat, mask, doff, noff = make_unique_rip_xref(pe, pe_plus, rva)
        lines.append(f"static const uint8_t kPat_{short}[{len(pat)}] = {{ {fmt_bytes(pat)} }};")
        lines.append(f"static const uint8_t kMask_{short}[{len(mask)}] = {{ {fmt_bytes(mask)} }};")
        lines.append(
            f'static const symres::RipXrefSig kSigRip_{short} = {{ "{short}", 0x{srva:X}, '
            f"kPat_{short}, kMask_{short}, {len(pat)}, {doff}, {noff}, 0x{rva:X} }};"
        )
        lines.append("")
        rip_count += 1

    lines.append("} // namespace fc6sig")
    lines.append("")

    with open(OUT_HEADER, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines))

    print(
        f"[OK] Generated {OUT_HEADER}: {direct_count} Direct + {call_count} CallXref + 3 VtableSlot + "
        f"1 derived InvalidDbRef + {rip_count} RipXref globals = "
        f"{direct_count + call_count + 3 + 1 + rip_count}/{len(all_rvas)} symbols (FirebombVtable=0x{fb_vt_rva:X}, EmpVtable=0x{emp_vt_rva:X})"
    )


if __name__ == "__main__":
    main()

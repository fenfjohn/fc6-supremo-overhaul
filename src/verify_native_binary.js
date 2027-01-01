'use strict';

const fs = require('fs');
const path = require('path');
const crypto = require('crypto');

const PROJECT_ROOT = path.resolve(__dirname, '..');
const GAME_DIR = process.env.FC6_GAME_DIR || path.resolve(PROJECT_ROOT, '..', 'Far Cry 6');

const DLL_PATH = path.join(PROJECT_ROOT, 'dist', 'native', 'fc6_supremo_overhaul.dll');
const PROXY_PATH = path.join(PROJECT_ROOT, 'dist', 'native', 'dinput8.dll');
const INI_PATH = path.join(PROJECT_ROOT, 'dist', 'native', 'fc6_supremo_overhaul.ini');
const CPP_PATH = path.join(PROJECT_ROOT, 'native', 'supremo_overhaul.cpp');
const FC_DLL_PATHS = [
  path.join(GAME_DIR, 'bin', 'FC_m64d3d12.dll'),
  path.join(GAME_DIR, 'bin_plus', 'FC_m64d3d12.dll'),
];

function assert(cond, msg) {
  if (!cond) throw new Error(`ASSERTION FAILED: ${msg}`);
}

function parsePE(buf) {
  assert(buf.readUInt16LE(0) === 0x5a4d, 'Not a valid MZ PE file');
  const peOff = buf.readUInt32LE(0x3c);
  assert(buf.readUInt32LE(peOff) === 0x00004550, 'Missing PE00 signature');
  const machine = buf.readUInt16LE(peOff + 4);
  const numSec = buf.readUInt16LE(peOff + 6);
  const optSize = buf.readUInt16LE(peOff + 20);
  const chars = buf.readUInt16LE(peOff + 22);
  const optOff = peOff + 24;
  const magic = buf.readUInt16LE(optOff);
  assert(machine === 0x8664 && magic === 0x020b, `Expected x64 PE32+, got machine=0x${machine.toString(16)} magic=0x${magic.toString(16)}`);
  const expRva = buf.readUInt32LE(optOff + 112);
  const impRva = buf.readUInt32LE(optOff + 120);

  const sections = [];
  for (let i = 0; i < numSec; i++) {
    const o = optOff + optSize + i * 40;
    sections.push({
      name: buf.slice(o, o + 8).toString('ascii').replace(/\0+$/, ''),
      vsize: buf.readUInt32LE(o + 8),
      va: buf.readUInt32LE(o + 12),
      rsize: buf.readUInt32LE(o + 16),
      raw: buf.readUInt32LE(o + 20),
    });
  }
  const toRaw = rva => {
    for (const s of sections) {
      if (rva >= s.va && rva < s.va + Math.max(s.vsize, s.rsize)) {
        const off = rva - s.va;
        if (off < s.rsize) return s.raw + off;
      }
    }
    return -1;
  };
  const readCstr = rva => {
    const raw = toRaw(rva);
    if (raw < 0) return '';
    const end = buf.indexOf(0, raw);
    return buf.slice(raw, end >= 0 ? end : raw + 128).toString('ascii');
  };

  const exports = [];
  if (expRva) {
    const eo = toRaw(expRva);
    const numNames = buf.readUInt32LE(eo + 24);
    const namesRaw = toRaw(buf.readUInt32LE(eo + 32));
    for (let i = 0; i < numNames; i++) {
      exports.push(readCstr(buf.readUInt32LE(namesRaw + i * 4)));
    }
  }

  const imports = [];
  if (impRva) {
    let io = toRaw(impRva);
    while (io >= 0 && io + 20 <= buf.length) {
      const nameRva = buf.readUInt32LE(io + 12);
      if (!nameRva) break;
      imports.push(readCstr(nameRva));
      io += 20;
    }
  }

  return { machine, chars, sections, exports, imports };
}

function checkStandaloneImports(imports, label) {
  const allowedSysDlls = new Set(['kernel32.dll', 'user32.dll', 'msvcrt.dll', 'ntdll.dll', 'advapi32.dll', 'ucrtbase.dll']);
  for (const imp of imports) {
    const lower = imp.toLowerCase();
    assert(
      allowedSysDlls.has(lower) || lower.startsWith('api-ms-win-'),
      `${label}: unexpected external runtime DLL dependency: ${imp}`
    );
  }
}

function main() {
  console.log('=== Verifying fc6_supremo_overhaul.dll, Multi-Plugin dinput8.dll & FC_m64d3d12.dll Signatures ===');

  // 1. Check fc6_supremo_overhaul.dll PE
  const dllBuf = fs.readFileSync(DLL_PATH);
  const sha = crypto.createHash('sha256').update(dllBuf).digest('hex');
  const dllPe = parsePE(dllBuf);
  assert((dllPe.chars & 0x2000) !== 0, 'fc6_supremo_overhaul.dll missing DLL bit');
  assert(dllPe.exports.includes('NAME') && dllPe.exports.includes('DESCRIPTION'), `Missing exports: ${dllPe.exports}`);
  checkStandaloneImports(dllPe.imports, 'fc6_supremo_overhaul.dll');
  console.log(`[PASS] fc6_supremo_overhaul.dll valid x64 DLL (${(dllBuf.length / 1024).toFixed(1)} KB, sha256=${sha.slice(0, 16)}, imports: ${dllPe.imports.join(', ')})`);

  // 2. Check unified Steam-compatible multi-plugin dinput8.dll PE + all 6 exact exports
  const proxyBuf = fs.readFileSync(PROXY_PATH);
  const proxySha = crypto.createHash('sha256').update(proxyBuf).digest('hex');
  const proxyPe = parsePE(proxyBuf);
  assert((proxyPe.chars & 0x2000) !== 0, 'dinput8.dll missing DLL bit');
  const expectedProxyExports = [
    'DirectInput8Create',
    'DllCanUnloadNow',
    'DllGetClassObject',
    'DllRegisterServer',
    'DllUnregisterServer',
    'GetdfDIJoystick',
  ];
  assert(proxyPe.exports.length === 6, `Expected 6 exports on dinput8.dll, got ${proxyPe.exports.length}: ${proxyPe.exports.join(', ')}`);
  for (const exp of expectedProxyExports) {
    assert(proxyPe.exports.includes(exp), `dinput8.dll missing export ${exp}`);
  }
  checkStandaloneImports(proxyPe.imports, 'dinput8.dll');
  console.log(`[PASS] Unified multi-plugin dinput8.dll valid x64 DLL (${(proxyBuf.length / 1024).toFixed(1)} KB, sha256=${proxySha.slice(0, 16)}, all 6 exports exact, imports: ${proxyPe.imports.join(', ')})`);

  // 3. Check INI
  const iniTxt = fs.readFileSync(INI_PATH, 'utf8');
  for (const key of [
    '[General]', 'HotReloadKey = 0x7A', 'EnableManualCancelOnSecondPress = 1', 'ProtectManualCancelDuringAnim = 1', 'ManualCancelDebounceSeconds = 0.40', 'AutoRepairFishingRodSlots = 1',
    '[Medic]', 'EnableMedicCombo = 1', 'EarlyLaunchOnAnimStart = 1', 'ExterminadorBurstSeconds = 1.00', 'SelfDamageImmunitySeconds = 3.0',
    '[Triador]', 'EnableTriadorEnhancement = 1', 'ContinuousAreaHeal = 1', 'PreserveLaVaritaAmmo = 1',
    '[SelfRevive]', 'EnablePriorityOverride = 1', 'DownedInvulSeconds = 3.0', 'PostReviveInvulSeconds = 6.0',
  ]) {
    assert(iniTxt.includes(key), `INI missing required entry "${key}"`);
  }
  console.log(`[PASS] Default INI valid (${iniTxt.length} bytes)`);

  // 4. Verify EVERY hook prologue and helper signature in supremo_overhaul.cpp against live FC_m64d3d12.dll (bin + bin_plus)
  const cpp = fs.readFileSync(CPP_PATH, 'utf8');
  const getConstRva = name => {
    const m = cpp.match(new RegExp(`constexpr\\s+uintptr_t\\s+${name}\\s*=\\s*0x([0-9a-fA-F]+);`));
    assert(m, `Could not parse ${name} from supremo_overhaul.cpp`);
    return parseInt(m[1], 16);
  };
  const getByteArray = name => {
    const m = cpp.match(new RegExp(`const\\s+uint8_t\\s+${name}\\[\\d+\\]\\s*=\\s*\\{([\\s\\S]*?)\\};`));
    assert(m, `Could not parse ${name} from supremo_overhaul.cpp`);
    const bytes = [...m[1].matchAll(/0x([0-9a-fA-F]{2})/g)].map(x => parseInt(x[1], 16));
    return Buffer.from(bytes);
  };

  const checks = [
    ['kRva_StartSuper', 'kPrologue_StartSuper'],
    ['kRva_TryStartSuper', 'kPrologue_TryStartSuper'],
    ['kRva_BP_Update', 'kPrologue_BP_Update'],
    ['kRva_CanWaitForRevive', 'kPrologue_CanWaitForRevive'],
    ['kRva_ManageDeathOrDown', 'kPrologue_ManageDeathOrDown'],
    ['kRva_HandleDamageStim', 'kPrologue_HandleDamageStim'],
    ['kRva_OnEnterSupremoState', 'kPrologue_OnEnterSupremoState'],
    ['kRva_IsTargetInDeepWaterOrSwimming', 'kPrologue_IsTargetInDeepWaterOrSwimming'],
    ['kRva_CanTriggerSuper', 'kPrologue_CanTriggerSuper'],
    ['kRva_SetIsDead', 'kPrologue_SetIsDead'],
    ['kRva_ApplyDamage', 'kPrologue_ApplyDamage'],
    ['kRva_HunterVision_v13', 'kPrologue_HunterVision_v13'],
    ['kRva_CRpgGearGrid_ValidateGridDesc', 'kPrologue_CRpgGearGrid_ValidateGridDesc'],
    ['kRva_CRpgInventoryItem_Unpack', 'kPrologue_CRpgInventoryItem_Unpack'],
    ['kRva_CRpgGearGrid_InitOrReconcile', 'kSig_CRpgGearGrid_InitOrReconcile'],
    ['kRva_CRpgGearGrid_ClearColumn', 'kSig_CRpgGearGrid_ClearColumn'],
    ['kRva_IsPawnSwimming', 'kSig_IsPawnSwimming'],
    ['kRva_ExtinguishFire', 'kSig_ExtinguishFire'],
    ['kRva_RequestRevive', 'kSig_RequestRevive'],
    ['kRva_PushTriggerFloat', 'kSig_PushTriggerFloat'],
    ['kRva_PushTriggerBool', 'kSig_PushTriggerBool'],
    ['kRva_ClearTrigger', 'kSig_ClearTrigger'],
    ['kRva_HasTrigger', 'kSig_HasTrigger'],
    ['kRva_IsActionAllowed', 'kSig_IsActionAllowed'],
    ['kRva_IsInState', 'kSig_IsInState'],
    ['kRva_StopSuper', 'kSig_StopSuper'],
    ['kRva_ISuperAbility_Factory', 'kSig_ISuperAbility_Factory'],
    ['kRva_HasBonusFlag', 'kSig_HasBonusFlag'],
    ['kRva_IsSuperReadyForSelfRevive', 'kSig_IsSuperReadyForSelfRevive'],
    ['kRva_GetBackpackWeapon', 'kSig_GetBackpackWeapon'],
    ['kRva_GetAbilityRadius', 'kSig_GetAbilityRadius'],
    ['kRva_DbRefLookup', 'kSig_DbRefLookup'],
    ['kRva_GetWpnCompFast', 'kSig_GetWpnCompFast'],
    ['kRva_GetWpnCompType', 'kSig_GetWpnCompType'],
    ['kRva_GetEntityCompSlow', 'kSig_GetEntityCompSlow'],
    ['kRva_GetMagCapacity', 'kSig_GetMagCapacity'],
    ['kRva_SetAmmoInClip', 'kSig_SetAmmoInClip'],
    ['kRva_CastArtilleryStrat', 'kSig_CastArtilleryStrat'],
    ['kRva_CollectArtilleryTargets', 'kSig_CollectArtilleryTargets'],
    ['kRva_SetArtilleryTargets', 'kSig_SetArtilleryTargets'],
    ['kRva_FreeTargetVec', 'kSig_FreeTargetVec'],
    ['kRva_GetWeaponHolder', 'kSig_GetWeaponHolder'],
    ['kRva_PoolUpdate', 'kSig_PoolUpdate'],
    ['kRva_Mortar_v48', 'kSig_Mortar_v48'],
    ['kRva_Mortar_v50', 'kSig_Mortar_v50'],
    ['kRva_Artillery_VFXStop', 'kSig_Artillery_VFXStop'],
    ['kRva_GetPawn', 'kSig_GetPawn'],
    ['kRva_GetCounters', 'kSig_GetCounters'],
    ['kRva_Adrenaline_v12', 'kSig_Adrenaline_v12'],
    ['kRva_Base_v10', 'kSig_Base_v10'],
    ['kRva_EMP_v9', 'kSig_EMP_v9'],
    ['kRva_EMP_v12', 'kSig_EMP_v12'],
    ['kRva_EMP_v13', 'kSig_EMP_v13'],
    ['kRva_EMP_v4', 'kSig_EMP_v4'],
    ['kRva_Firebomb_v12', 'kSig_Firebomb_v12'],
    ['kRva_Firebomb_v13', 'kSig_Firebomb_v13'],
    ['kRva_Firebomb_v4', 'kSig_Firebomb_v4'],
    ['kRva_Artillery_v12', 'kSig_Artillery_v12'],
    ['kRva_Medic_v12', 'kSig_Medic_v12'],
    ['kRva_Medic_v13', 'kSig_Medic_v13'],
    ['kRva_Medic_v4', 'kSig_Medic_v4'],
    ['kRva_FindLocalPlayerByEntId', 'kSig_FindLocalPlayerByEntId'],
    ['kRva_IsPlayerLocal', 'kSig_IsPlayerLocal'],
    ['kRva_OnNetReplicatedSuperState', 'kPrologue_OnNetReplicatedSuperState'],
    ['kRva_CNetObjectRef_IsValid', 'kSig_CNetObjectRef_IsValid'],
    ['kRva_IsValidItemDescriptorRef', 'kSig_IsValidItemDescriptorRef'],
    ['kRva_IsLocalPlayerHandle', 'kSig_IsLocalPlayerHandle'],
    ['kRva_GetHunterVisionWpnItemId', 'kSig_GetHunterVisionWpnItemId'],
    ['kRva_GetWpnCompByItemId', 'kSig_GetWpnCompByItemId'],
  ];

  const invalidRefRva = getConstRva('kRva_Global_InvalidDbRef');
  for (const fcPath of FC_DLL_PATHS) {
    if (!fs.existsSync(fcPath)) {
      console.log(`[SKIP] ${fcPath} not present`);
      continue;
    }
    const fd = fs.openSync(fcPath, 'r');
    const hdr = Buffer.alloc(0x1000);
    fs.readSync(fd, hdr, 0, 0x1000, 0);
    const peOff = hdr.readUInt32LE(0x3c);
    const numSec = hdr.readUInt16LE(peOff + 6);
    const optSize = hdr.readUInt16LE(peOff + 20);
    const secs = [];
    for (let i = 0; i < numSec; i++) {
      const o = peOff + 24 + optSize + i * 40;
      secs.push({
        va: hdr.readUInt32LE(o + 12),
        rsize: hdr.readUInt32LE(o + 16),
        raw: hdr.readUInt32LE(o + 20),
      });
    }
    const toRawFC = rva => {
      for (const s of secs) if (rva >= s.va && rva < s.va + s.rsize) return s.raw + (rva - s.va);
      return -1;
    };
    const readFC = (rva, len) => {
      const raw = toRawFC(rva);
      assert(raw >= 0, `RVA 0x${rva.toString(16)} out of range in ${fcPath}`);
      const b = Buffer.alloc(len);
      fs.readSync(fd, b, 0, len, raw);
      return b;
    };

    console.log(`\n--- Checking ${fcPath} ---`);
    for (const [rvaName, arrName] of checks) {
      const rva = getConstRva(rvaName);
      const expected = getByteArray(arrName);
      const actual = readFC(rva, expected.length);
      assert(actual.equals(expected), `Signature mismatch in ${fcPath} for ${rvaName} @ 0x${rva.toString(16)}! Actual=${actual.toString('hex')}`);
    }
    console.log(`[PASS] All ${checks.length} signatures matched 100% in ${fcPath}`);

    for (const [name, prefixLen] of [['kRva_StartSuper', 10], ['kRva_TryStartSuper', 6], ['kRva_CanTriggerSuper', 7]]) {
      const rva = getConstRva(name);
      const b = readFC(rva, prefixLen + 7);
      assert(b[prefixLen] === 0x48 && b[prefixLen + 1] === 0x8b && b[prefixLen + 2] === 0x05, `Expected 48 8B 05 in ${name}`);
      const disp = b.readInt32LE(prefixLen + 3);
      const target = (rva + prefixLen + 7 + disp) >>> 0;
      assert(target === invalidRefRva, `${fcPath}: ${name} RIP target 0x${target.toString(16)} != 0x${invalidRefRva.toString(16)}`);
    }
    console.log(`[PASS] All 3 RIP-relative targets matched 0x${invalidRefRva.toString(16)} in ${fcPath}`);

    // 5. Verify EVERY dynamic cross-build signature in fc6_signatures.h is STRICTLY UNIQUE (count == 1) & exact!
    const sigHdr = fs.readFileSync(path.join(PROJECT_ROOT, 'native', 'fc6_signatures.h'), 'utf8');
    const codeSec = secs[0];
    const codeBuf = Buffer.alloc(codeSec.rsize);
    fs.readSync(fd, codeBuf, 0, codeSec.rsize, codeSec.raw);
    const arrays = new Map();
    for (const m of sigHdr.matchAll(/static const uint8_t (\w+)\[\d+\] = \{ ([^}]+) \};/g)) {
      arrays.set(m[1], Buffer.from(m[2].split(',').map(x => parseInt(x.trim(), 16))));
    }
    const findUnique = (pat, mask) => {
      let anchorOff = -1;
      for (let i = 0; i + 4 <= pat.length; i++) {
        if (mask[i] && mask[i + 1] && mask[i + 2] && mask[i + 3]) { anchorOff = i; break; }
      }
      assert(anchorOff >= 0, 'Pattern lacks 4 contiguous solid bytes');
      const anchor = pat.subarray(anchorOff, anchorOff + 4);
      const hits = [];
      let idx = 0;
      while (idx < codeBuf.length) {
        const f = codeBuf.indexOf(anchor, idx);
        if (f < 0) break;
        const base = f - anchorOff;
        if (base >= 0 && base + pat.length <= codeBuf.length) {
          let ok = true;
          for (let i = 0; i < pat.length; i++) {
            if (mask[i] && codeBuf[base + i] !== pat[i]) { ok = false; break; }
          }
          if (ok) { hits.push(base); if (hits.length > 2) break; }
        }
        idx = f + 1;
      }
      return hits;
    };
    let dynOk = 0;
    for (const m of sigHdr.matchAll(/kSig_(\w+) = \{ "[^"]+", 0x([0-9A-Fa-f]+), (\w+), (\w+), (\d+) \};/g)) {
      const name = m[1], hintRva = parseInt(m[2], 16), pat = arrays.get(m[3]), mask = arrays.get(m[4]);
      const hits = findUnique(pat, mask);
      assert(hits.length === 1 && codeSec.va + hits[0] === hintRva, `DirectSig ${name} failed in ${fcPath}: hits=${hits.map(x => '0x' + (codeSec.va + x).toString(16))}`);
      dynOk++;
    }
    for (const m of sigHdr.matchAll(/kSigCall_(\w+) = \{ "[^"]+", 0x([0-9A-Fa-f]+), (\w+), (\w+), (\d+), (\d+), 0x([0-9A-Fa-f]+), (nullptr|\w+), (nullptr|\w+), (\d+) \};/g)) {
      const name = m[1], srva = parseInt(m[2], 16), cpat = arrays.get(m[3]), cmask = arrays.get(m[4]), callOff = parseInt(m[6], 10);
      const tgtRva = parseInt(m[7], 16), tpatName = m[8], tmaskName = m[9];
      const hits = findUnique(cpat, cmask);
      assert(hits.length === 1 && codeSec.va + hits[0] === srva, `CallXrefSig ${name} caller failed in ${fcPath}`);
      const rel = codeBuf.readInt32LE(hits[0] + callOff + 1);
      const resolved = (codeSec.va + hits[0] + callOff + 5 + rel) >>> 0;
      assert(resolved === tgtRva, `CallXrefSig ${name} target mismatch in ${fcPath}: 0x${resolved.toString(16)} != 0x${tgtRva.toString(16)}`);
      if (tpatName !== 'nullptr') {
        const tpat = arrays.get(tpatName), tmask = arrays.get(tmaskName);
        const tOff = tgtRva - codeSec.va;
        for (let i = 0; i < tpat.length; i++) if (tmask[i]) assert(codeBuf[tOff + i] === tpat[i], `CallXrefSig ${name} target byte mismatch`);
      }
      dynOk++;
    }
    for (const m of sigHdr.matchAll(/kSigRip_(\w+) = \{ "[^"]+", 0x([0-9A-Fa-f]+), (\w+), (\w+), (\d+), (\d+), (\d+), 0x([0-9A-Fa-f]+) \};/g)) {
      const name = m[1], srva = parseInt(m[2], 16), pat = arrays.get(m[3]), mask = arrays.get(m[4]);
      const doff = parseInt(m[6], 10), noff = parseInt(m[7], 10), tgtRva = parseInt(m[8], 16);
      const hits = findUnique(pat, mask);
      assert(hits.length === 1 && codeSec.va + hits[0] === srva, `RipXrefSig ${name} ref failed in ${fcPath}`);
      const disp = codeBuf.readInt32LE(hits[0] + doff);
      const resolved = (codeSec.va + hits[0] + noff + disp) >>> 0;
      assert(resolved === tgtRva, `RipXrefSig ${name} target mismatch in ${fcPath}: 0x${resolved.toString(16)} != 0x${tgtRva.toString(16)}`);
      dynOk++;
    }
    console.log(`[PASS] All ${dynOk} dynamic AOB/Xref signatures verified UNIQUE (count==1) & EXACT in ${fcPath}`);
    fs.closeSync(fd);
  }
  console.log('\nALL NATIVE BINARY & SIGNATURE CHECKS PASSED!');
}

main();

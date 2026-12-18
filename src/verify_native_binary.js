'use strict';

const fs = require('fs');
const crypto = require('crypto');

const DLL_PATH = 'E:\\fc6\\fc6_supremo_overhaul\\dist\\native\\fc6_supremo_overhaul.dll';
const PROXY_PATH = 'E:\\fc6\\fc6_supremo_overhaul\\dist\\native\\version.dll';
const INI_PATH = 'E:\\fc6\\fc6_supremo_overhaul\\dist\\native\\fc6_supremo_overhaul.ini';
const CPP_PATH = 'E:\\fc6\\fc6_supremo_overhaul\\native\\supremo_overhaul.cpp';
const FC_DLL_PATH = 'E:\\fc6\\Far Cry 6\\bin\\FC_m64d3d12.dll';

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
  console.log('=== Verifying fc6_supremo_overhaul.dll, Multi-Plugin version.dll & FC_m64d3d12.dll Signatures ===');

  // 1. Check fc6_supremo_overhaul.dll PE
  const dllBuf = fs.readFileSync(DLL_PATH);
  const sha = crypto.createHash('sha256').update(dllBuf).digest('hex');
  const dllPe = parsePE(dllBuf);
  assert((dllPe.chars & 0x2000) !== 0, 'fc6_supremo_overhaul.dll missing DLL bit');
  assert(dllPe.exports.includes('NAME') && dllPe.exports.includes('DESCRIPTION'), `Missing exports: ${dllPe.exports}`);
  checkStandaloneImports(dllPe.imports, 'fc6_supremo_overhaul.dll');
  console.log(`[PASS] fc6_supremo_overhaul.dll valid x64 DLL (${(dllBuf.length / 1024).toFixed(1)} KB, sha256=${sha.slice(0, 16)}, imports: ${dllPe.imports.join(', ')})`);

  // 2. Check multi-plugin version.dll PE + all 17 exact exports
  const proxyBuf = fs.readFileSync(PROXY_PATH);
  const proxyPe = parsePE(proxyBuf);
  assert((proxyPe.chars & 0x2000) !== 0, 'version.dll missing DLL bit');
  const expectedProxyExports = [
    'GetFileVersionInfoA', 'GetFileVersionInfoByHandle',
    'GetFileVersionInfoExA', 'GetFileVersionInfoExW',
    'GetFileVersionInfoSizeA', 'GetFileVersionInfoSizeExA',
    'GetFileVersionInfoSizeExW', 'GetFileVersionInfoSizeW',
    'GetFileVersionInfoW', 'VerFindFileA', 'VerFindFileW',
    'VerInstallFileA', 'VerInstallFileW', 'VerLanguageNameA',
    'VerLanguageNameW', 'VerQueryValueA', 'VerQueryValueW',
  ];
  assert(proxyPe.exports.length === 17, `Expected 17 exports on version.dll, got ${proxyPe.exports.length}`);
  for (const exp of expectedProxyExports) {
    assert(proxyPe.exports.includes(exp), `version.dll missing export ${exp}`);
  }
  checkStandaloneImports(proxyPe.imports, 'version.dll');
  console.log(`[PASS] Multi-plugin version.dll valid x64 DLL (${(proxyBuf.length / 1024).toFixed(1)} KB, all 17 exports exact, imports: ${proxyPe.imports.join(', ')})`);

  // 3. Check INI
  const iniTxt = fs.readFileSync(INI_PATH, 'utf8');
  for (const key of [
    '[General]', 'HotReloadKey = 0x7A', 'EnableManualCancelOnSecondPress = 1', 'ProtectManualCancelDuringAnim = 1', 'ManualCancelDebounceSeconds = 0.40',
    '[Medic]', 'EnableMedicCombo = 1', 'EarlyLaunchOnAnimStart = 1', 'ExterminadorBurstSeconds = 1.00', 'SelfDamageImmunitySeconds = 3.0',
    '[Triador]', 'EnableTriadorEnhancement = 1', 'ContinuousAreaHeal = 1',
    '[SelfRevive]', 'EnablePriorityOverride = 1', 'DownedInvulSeconds = 3.0', 'PostReviveInvulSeconds = 6.0',
  ]) {
    assert(iniTxt.includes(key), `INI missing required entry "${key}"`);
  }
  console.log(`[PASS] Default INI valid (${iniTxt.length} bytes)`);

  // 4. Verify EVERY hook prologue and helper signature in supremo_overhaul.cpp against live FC_m64d3d12.dll
  const fd = fs.openSync(FC_DLL_PATH, 'r');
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
    assert(raw >= 0, `RVA 0x${rva.toString(16)} out of range`);
    const b = Buffer.alloc(len);
    fs.readSync(fd, b, 0, len, raw);
    return b;
  };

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
  ];

  for (const [rvaName, arrName] of checks) {
    const rva = getConstRva(rvaName);
    const expected = getByteArray(arrName);
    const actual = readFC(rva, expected.length);
    assert(actual.equals(expected), `Signature mismatch for ${rvaName} @ 0x${rva.toString(16)}! Actual=${actual.toString('hex')}`);
    console.log(`[PASS] Signature match: ${rvaName} @ 0x${rva.toString(16)} (${expected.length}B exact)`);
  }

  // Also check StartSuper & TryStartSuper RIP-relative targets resolve strictly to kRva_Global_InvalidDbRef
  const invalidRefRva = getConstRva('kRva_Global_InvalidDbRef');
  for (const [name, prefixLen] of [['kRva_StartSuper', 10], ['kRva_TryStartSuper', 6]]) {
    const rva = getConstRva(name);
    const b = readFC(rva, prefixLen + 7);
    assert(b[prefixLen] === 0x48 && b[prefixLen + 1] === 0x8b && b[prefixLen + 2] === 0x05, `Expected 48 8B 05 in ${name}`);
    const disp = b.readInt32LE(prefixLen + 3);
    const target = (rva + prefixLen + 7 + disp) >>> 0;
    assert(target === invalidRefRva, `${name} RIP target 0x${target.toString(16)} != 0x${invalidRefRva.toString(16)}`);
    console.log(`[PASS] RIP-relative target verified: ${name} -> 0x${target.toString(16)}`);
  }

  fs.closeSync(fd);
  console.log('\nALL NATIVE BINARY & SIGNATURE CHECKS PASSED!');
}

main();

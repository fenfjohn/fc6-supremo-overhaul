'use strict';

const fs = require('fs');
const path = require('path');
const zlib = require('zlib');
const assert = require('assert');
const { execFileSync } = require('child_process');

const PROJECT_ROOT = path.resolve(__dirname, '..');
const TAKEDOWN_DIR = process.env.FC6_TAKEDOWN_DIR || path.resolve(PROJECT_ROOT, '..', 'fc6_takedown_randomizer');
const STUDIO_DIR = process.env.FC6_STUDIO_DIR || path.resolve(PROJECT_ROOT, '..', 'fc6_gear_perk_studio');

const {
  FatArchive,
  COMMON_FAT,
  COMMON_DAT,
  INSTALLPKG_FAT,
  INSTALLPKG_DAT,
} = require(path.join(TAKEDOWN_DIR, 'src', 'fat_reader'));
const {
  parseNbcf,
  serializeNbcf,
  cloneNbcfNode,
  getField,
} = require(path.join(TAKEDOWN_DIR, 'src', 'nbcf'));
const {
  crc32HexLE,
  id64ToHexLE,
  float32ToHexLE,
} = require(path.join(STUDIO_DIR, 'compiler', 'build_mod'));

const DIST_A3 = path.join(PROJECT_ROOT, 'dist', 'SupremoOverhaul_Base.a3');
const INSTALLER_A3 = path.join(
  process.env.FC6_INSTALLER_DIR || path.join(STUDIO_DIR, 'tools', 'FCModInstaller', 'FCModInstaller', 'ModifiedFilesFC6'),
  'SupremoOverhaul_Base.a3'
);
const FCB_CONVERTER = process.env.FC6_FCB_CONVERTER ||
  path.join(STUDIO_DIR, 'tools', 'FCBConverter', 'FCBConverter', 'FCBConverter.exe');
const SCRATCH_DIR = path.join(PROJECT_ROOT, 'scratch');

function readZipEntries(zipBuf) {
  const entries = new Map();
  let p = 0;
  while (p + 30 <= zipBuf.length && zipBuf.readUInt32LE(p) === 0x04034B50) {
    const method = zipBuf.readUInt16LE(p + 8);
    const compSize = zipBuf.readUInt32LE(p + 18);
    const uncompSize = zipBuf.readUInt32LE(p + 22);
    const nameLen = zipBuf.readUInt16LE(p + 26);
    const extraLen = zipBuf.readUInt16LE(p + 28);
    const nameStart = p + 30;
    const name = zipBuf.subarray(nameStart, nameStart + nameLen).toString('utf8');
    const dataStart = nameStart + nameLen + extraLen;
    const compData = zipBuf.subarray(dataStart, dataStart + compSize);
    let raw;
    if (method === 0) raw = Buffer.from(compData);
    else if (method === 8) raw = zlib.inflateRawSync(compData);
    else throw new Error(`Unsupported ZIP compression method ${method} for ${name}`);
    assert.strictEqual(raw.length, uncompSize, `Size mismatch for ${name}`);
    entries.set(name, raw);
    p = dataStart + compSize;
  }
  return entries;
}

function parseXmlTree(xmlText) {
  const clean = xmlText
    .replace(/^\uFEFF/, '')
    .replace(/<\?xml[\s\S]*?\?>/g, '')
    .replace(/<!--[\s\S]*?-->/g, '');
  const root = { tag: '__root__', attrs: {}, children: [], text: '' };
  const stack = [root];
  const tokenRe = /<(\/?)([A-Za-z_][\w:-]*)([^>]*?)(\/?)>|([^<]+)/g;
  let m;
  while ((m = tokenRe.exec(clean))) {
    if (m[5] !== undefined) {
      const t = m[5].trim();
      if (t) stack[stack.length - 1].text += t;
      continue;
    }
    const isClose = m[1] === '/';
    const tag = m[2];
    const attrStr = m[3] || '';
    const isSelf = m[4] === '/';
    if (isClose) {
      const popped = stack.pop();
      assert(popped && popped.tag === tag, `Mismatched XML close tag </${tag}>`);
      continue;
    }
    const attrs = {};
    const aRe = /([\w:-]+)="([^"]*)"/g;
    let am;
    while ((am = aRe.exec(attrStr))) attrs[am[1]] = am[2];
    const node = { tag, attrs, children: [], text: '' };
    stack[stack.length - 1].children.push(node);
    if (!isSelf) stack.push(node);
  }
  assert.strictEqual(stack.length, 1, 'Unclosed XML tags remain');
  return root.children[0];
}

function hexToHash(hStr) {
  return parseInt(hStr, 16) >>> 0;
}

function hasNbcfFieldMatch(node, fieldHashU32, valueHexUpper) {
  for (const f of node.fields) {
    if ((f.hash >>> 0) === fieldHashU32 && f.data.toString('hex').toUpperCase() === valueHexUpper) {
      return true;
    }
  }
  for (const ch of node.children) {
    if (hasNbcfFieldMatch(ch, fieldHashU32, valueHexUpper)) return true;
  }
  return false;
}

function findNbcfObjectsByHash(node, targetHashU32, out = []) {
  if ((node.hash >>> 0) === targetHashU32) out.push(node);
  for (const ch of node.children) findNbcfObjectsByHash(ch, targetHashU32, out);
  return out;
}

function findNbcfParent(root, target) {
  for (const ch of root.children) {
    if (ch === target) return root;
    const p = findNbcfParent(ch, target);
    if (p) return p;
  }
  return null;
}

function applyXmlPatchToNbcfNode(targetObj, patchObj) {
  if (patchObj.attrs.clearNodeBeforeInsert === '1') {
    targetObj.children = [];
  }
  for (const ch of patchObj.children) {
    if (ch.tag === 'primaryKey') continue;
    if (ch.tag === 'field') {
      const fHashU32 = hexToHash(ch.attrs.hash);
      const dataBuf = Buffer.from(ch.text.trim(), 'hex');
      if (ch.attrs.addNode === '1') {
        assert(
          !targetObj.fields.some(f => (f.hash >>> 0) === fHashU32),
          `Duplicate addNode field hash=${ch.attrs.hash} inside object=0x${targetObj.hash.toString(16)}`
        );
        targetObj.fields.push({ hash: fHashU32, data: dataBuf });
      } else {
        const existing = getField(targetObj, fHashU32);
        assert(
          existing,
          `Expected existing field hash=${ch.attrs.hash} inside object=0x${targetObj.hash.toString(16)}`
        );
        existing.data = dataBuf;
      }
      continue;
    }
    if (ch.tag === 'object') {
      const oHashU32 = hexToHash(ch.attrs.hash);
      if (ch.attrs.addNode === '1') {
        const newObj = { hash: oHashU32, fields: [], children: [] };
        targetObj.children.push(newObj);
        applyXmlPatchToNbcfNode(newObj, ch);
        continue;
      }
      const pk = ch.children.find(c => c.tag === 'primaryKey');
      if (pk) {
        const pkHashU32 = hexToHash(pk.attrs.hash);
        const pkVal = pk.text.trim().toUpperCase();
        const candidates = targetObj.children.filter(
          c => (c.hash >>> 0) === oHashU32 && hasNbcfFieldMatch(c, pkHashU32, pkVal)
        );
        assert(
          candidates.length > 0,
          `primaryKey match not found: object=${ch.attrs.hash} key=${pk.attrs.hash} val=${pkVal}`
        );
        let matched = candidates[0];
        if (pk.attrs.makeParentDuplicate === '1') {
          const dup = cloneNbcfNode(matched);
          targetObj.children.push(dup);
          matched = dup;
        }
        applyXmlPatchToNbcfNode(matched, ch);
      } else {
        const matched = targetObj.children.find(c => (c.hash >>> 0) === oHashU32);
        assert(
          matched,
          `Expected child object hash=${ch.attrs.hash} inside object=0x${targetObj.hash.toString(16)}`
        );
        applyXmlPatchToNbcfNode(matched, ch);
      }
    }
  }
}

function applyTopLevelReplaceToNbcf(rootNode, replaceNode) {
  for (const patchObj of replaceNode.children) {
    if (patchObj.tag !== 'object') continue;
    const oHashU32 = hexToHash(patchObj.attrs.hash);
    const pk = patchObj.children.find(c => c.tag === 'primaryKey');
    if (!pk) {
      let target = null;
      if ((rootNode.hash >>> 0) === oHashU32) {
        target = rootNode;
      } else {
        const matches = findNbcfObjectsByHash(rootNode, oHashU32);
        assert.strictEqual(
          matches.length,
          1,
          `Top-level object ${patchObj.attrs.hash} without primaryKey must be unique (found ${matches.length})`
        );
        target = matches[0];
      }
      applyXmlPatchToNbcfNode(target, patchObj);
      continue;
    }
    const pkHashU32 = hexToHash(pk.attrs.hash);
    const pkVal = pk.text.trim().toUpperCase();
    const matchedOrig = findNbcfObjectsByHash(rootNode, oHashU32).find(o =>
      hasNbcfFieldMatch(o, pkHashU32, pkVal)
    );
    assert(
      matchedOrig,
      `Top-level primaryKey not found: object=${patchObj.attrs.hash} pk=${pk.attrs.hash} val=${pkVal}`
    );
    let target = matchedOrig;
    if (pk.attrs.makeParentDuplicate === '1') {
      const parent = findNbcfParent(rootNode, matchedOrig);
      assert(parent, 'Cannot find parent for makeParentDuplicate');
      const dup = cloneNbcfNode(matchedOrig);
      parent.children.push(dup);
      target = dup;
    }
    applyXmlPatchToNbcfNode(target, patchObj);
  }
}

function openVanillaFat(fatPath, datPath, tmpDir) {
  const bakPath = `${fatPath}.rtroBak`;
  if (fs.existsSync(bakPath)) {
    const raw = fs.readFileSync(bakPath);
    const fatOff = raw.indexOf('2TAF');
    if (fatOff >= 0) {
      fs.mkdirSync(tmpDir, { recursive: true });
      const tmpFat = path.join(tmpDir, path.basename(fatPath));
      fs.writeFileSync(tmpFat, raw.subarray(fatOff));
      return new FatArchive(tmpFat, datPath);
    }
  }
  return new FatArchive(fatPath, datPath);
}

function main() {
  console.log('=== Verifying SupremoOverhaul_Base.a3 ===');
  assert(fs.existsSync(DIST_A3), `Missing ${DIST_A3}`);
  assert(fs.existsSync(INSTALLER_A3), `Missing ${INSTALLER_A3}`);

  const distBuf = fs.readFileSync(DIST_A3);
  const instBuf = fs.readFileSync(INSTALLER_A3);
  assert(distBuf.equals(instBuf), 'dist and ModifiedFilesFC6 .a3 copies are not byte-identical!');
  console.log(`[PASS] dist and ModifiedFilesFC6 .a3 are byte-identical (${distBuf.length} bytes)`);

  const entries = readZipEntries(distBuf);
  assert(entries.has('info.xml'), 'Missing info.xml in .a3');
  assert(entries.has('info_replace.xml'), 'Missing info_replace.xml in .a3');

  const infoXmlTxt = entries.get('info.xml').toString('utf8');
  const replaceXmlTxt = entries.get('info_replace.xml').toString('utf8');
  const infoDoc = parseXmlTree(infoXmlTxt);
  const replaceDoc = parseXmlTree(replaceXmlTxt);
  assert.strictEqual(infoDoc.tag, 'PackageInfo');
  assert.strictEqual(replaceDoc.tag, 'PackageInfoReplace');
  assert(infoDoc.children.some(c => c.tag === 'Name'), 'info.xml must have <Name>');
  assert(!replaceDoc.children.some(c => c.tag === 'Name'), 'info_replace.xml must NOT have <Name>');
  console.log('[PASS] Combined info.xml + unnamed info_replace.xml structure valid');

  const commonFat = openVanillaFat(COMMON_FAT, COMMON_DAT, path.join(SCRATCH_DIR, 'verify_fats'));
  const instFat = openVanillaFat(INSTALLPKG_FAT, INSTALLPKG_DAT, path.join(SCRATCH_DIR, 'verify_fats'));

  try {
    // 1. Verify Phoenix .spx 1-byte grid patches
    const pairsNode = infoDoc.children.find(c => c.tag === 'Pairs');
    assert(pairsNode && pairsNode.children.length === 2, 'Expected 2 <Pair> entries in info.xml');
    const rowTag = Buffer.from('e7d8e3350008', 'hex');
    for (const pair of pairsNode.children) {
      const src = pair.children.find(c => c.tag === 'Source').text.trim();
      const tgt = pair.children.find(c => c.tag === 'Target').text.trim();
      const toDats = pair.children.find(c => c.tag === 'ToDatFiles').children.map(d => d.text.trim());
      assert(entries.has(src), `Missing ZIP pair entry ${src}`);
      const patchedSpx = entries.get(src);
      const vanillaSpx = commonFat.readByPath(tgt);
      assert.strictEqual(patchedSpx.length, vanillaSpx.length, `SPX length changed for ${tgt}`);
      const rowOff = vanillaSpx.indexOf(rowTag) + rowTag.length;
      const oldRows = vanillaSpx.readInt32LE(rowOff);
      const newRows = patchedSpx.readInt32LE(rowOff);
      assert.strictEqual(oldRows, 6);
      assert.strictEqual(newRows, 99);
      let diffCount = 0;
      for (let i = 0; i < vanillaSpx.length; i++) if (vanillaSpx[i] !== patchedSpx[i]) diffCount++;
      assert.strictEqual(diffCount, 1, `Expected 1-byte diff in ${tgt}, got ${diffCount}`);
      if (toDats.includes('worlds\\installpkg.fat')) {
        assert(instFat.hasPath(tgt), `${tgt} missing in installpkg.fat`);
      }
      console.log(`[PASS] SPX 1-byte grid unlock verified: ${path.basename(tgt)} (${oldRows}->${newRows} rows @ 0x${rowOff.toString(16)})`);
    }

    // 2. Apply EVERY <Replace> block against vanilla NBCF trees & verify binary round-trip
    const replacesNode = replaceDoc.children.find(c => c.tag === 'Replaces');
    assert(replacesNode && replacesNode.children.length === 5, 'Expected 5 <Replace> blocks');

    const vanillaMap = new Map([
      ['databases\\generic\\statedatalibrary##statedatalibrary.ndb', 'databases\\generic\\statedatalibrary##statedatalibrary.ndb'],
      ['generated\\nomadobjecttemplates_rt.fcb', 'generated\\nomadobjecttemplates_rt.fcb'],
      ['databases\\generic\\itemdescriptor.ndb', 'databases\\generic\\itemdescriptor.ndb'],
      ['databases\\generic\\rpgbackpackdefinition.ndb', 'databases\\generic\\rpgbackpackdefinition.ndb'],
      ['common.dbt.fcb', 'common.dbt.fcb'],
    ]);

    const patchedTrees = new Map();
    for (const rep of replacesNode.children) {
      const reqFile = rep.attrs.RequiredFile;
      const fatPath = vanillaMap.get(reqFile);
      assert(fatPath, `Unexpected RequiredFile: ${reqFile}`);
      const parsed = parseNbcf(commonFat.readByPath(fatPath));
      applyTopLevelReplaceToNbcf(parsed.root, rep);
      const serialized = serializeNbcf(parsed.root, { flags: parsed.flags });
      const reparsed = parseNbcf(serialized);
      assert(reparsed.totalObjs > 0, `Round-trip NBCF invalid for ${reqFile}`);
      patchedTrees.set(reqFile, reparsed.root);
      console.log(`[PASS] Applied Replace + NBCF round-trip on ${reqFile} (${(serialized.length / 1024).toFixed(1)} KB, ${reparsed.totalObjs} objs)`);
    }

    // 3. Semantic assertions on patched NBCF trees
    // 3a. StateDataLibrary Jetpack velocity/accel/height
    const sdlRoot = patchedTrees.get('databases\\generic\\statedatalibrary##statedatalibrary.ndb');
    const jpState = findNbcfObjectsByHash(sdlRoot, 0x0DABF7A1);
    assert(jpState.length >= 1);
    const jetpackBlock = findNbcfObjectsByHash(sdlRoot, 0x45E9858D).find(o => hasNbcfFieldMatch(o, 0x49BF3666, '6F1D1C12'));
    const jpLeaf = findNbcfObjectsByHash(jetpackBlock, 0x0DABF7A1)[0];
    assert.strictEqual(getField(jpLeaf, 0x5829CF1D).data.toString('hex').toUpperCase(), float32ToHexLE(600.0));
    assert.strictEqual(getField(jpLeaf, 0xB99DD5AE).data.toString('hex').toUpperCase(), float32ToHexLE(32.0));
    assert.strictEqual(getField(jpLeaf, 0x904B87E2).data.toString('hex').toUpperCase(), float32ToHexLE(2.5));
    console.log('[PASS] CStateJetpackData accel=600, speed=32, height=2.5 verified');

    // 3b. BonusService supremo_ultimate_buff + CountersService + ReviveService
    const notRoot = patchedTrees.get('generated\\nomadobjecttemplates_rt.fcb');
    const allTpls = findNbcfObjectsByHash(notRoot, 0x6E167DD5).filter(o => getField(o, 0xC821B0C6));
    const byTplName = new Map();
    for (const t of allTpls) {
      const f = getField(t, 0xC821B0C6);
      const end = f.data[f.data.length - 1] === 0 ? f.data.length - 1 : f.data.length;
      byTplName.set(f.data.subarray(0, end).toString('utf8'), t);
    }

    assert(byTplName.has('GadgetProperties:FCX.Jetpack_NoFire'), 'Missing duplicated GadgetProperties:FCX.Jetpack_NoFire');
    const bonusSvc = byTplName.get('BonusService:Bonus.BonusService');
    const planHashHex = crc32HexLE('supremo_ultimate_buff');
    const compPlan = findNbcfObjectsByHash(bonusSvc, 0x7D9E97B2).find(o =>
      hasNbcfFieldMatch(o, 0x5E237E06, planHashHex) && o.fields.some(f => (f.hash >>> 0) === 0x5E237E06 && f.data.toString('hex').toUpperCase() === planHashHex)
    );
    assert(compPlan, 'supremo_ultimate_buff not found in patched BonusService');
    const innerPlan = compPlan.children.find(c => (c.hash >>> 0) === 0x7D9E97B2);
    assert.strictEqual(getField(innerPlan, 0x2D06EB93).data.toString('hex').toUpperCase(), '00', 'bAllowMultipleInstances must be 00');
    const bonusList = innerPlan.children.find(c => (c.hash >>> 0) === 0x4A88F64E).children.filter(c => (c.hash >>> 0) === 0x5E59507E);
    assert.strictEqual(bonusList.length, 10, `Expected 10 bonuses in supremo_ultimate_buff, got ${bonusList.length}`);
    const attrs = new Set(bonusList.map(b => getField(b, 0x5CDB3219).data.readInt32LE(0)));
    for (const reqAttr of [17, 18, 44, 199, 457, 64, 41, 438, 42, 4]) {
      assert(attrs.has(reqAttr), `Missing merged attribute ${reqAttr} in supremo_ultimate_buff`);
    }
    console.log('[PASS] Jetpack_NoFire & supremo_ultimate_buff (10 composite attributes, non-stacking) verified');

    const counters = [...byTplName.entries()].filter(([n]) => /^CountersService:/i.test(n));
    assert.strictEqual(counters.length, 7);
    for (const [, cs] of counters) {
      const n2 = cs.children.find(c => (c.hash >>> 0) === 0xB96328AF).children.find(c => (c.hash >>> 0) === 0xC9762625);
      assert.strictEqual(getField(n2, 0x405EF4A5).data.toString('hex').toUpperCase(), '00000000');
    }
    const revives = [...byTplName.entries()].filter(([n]) => /^ReviveService:/i.test(n));
    assert.strictEqual(revives.length, 5);
    for (const [, rs] of revives) {
      assert.strictEqual(getField(rs, 0x606575FF).data.toString('hex').toUpperCase(), '00000000');
      assert.strictEqual(getField(rs, 0xDF395062).data.toString('hex').toUpperCase(), '00000000');
      assert.strictEqual(getField(rs, 0x2E3911EB).data.toString('hex').toUpperCase(), float32ToHexLE(6.0));
      assert.strictEqual(getField(rs, 0x893FCED3).data.toString('hex').toUpperCase(), float32ToHexLE(100.0));
    }
    console.log('[PASS] All 7 CountersService (0.0x revive dmg) & 5 ReviveService (0s CD, 0x dmg, 6s post-invul, 100m water) verified');

    const poisonWpn = byTplName.get('WeaponProperties:FC6.PoisonStrikeWeapon');
    assert(poisonWpn, 'Missing WeaponProperties:FC6.PoisonStrikeWeapon');
    const pCommon = poisonWpn.children.find(c => (c.hash >>> 0) === 0xFC33DE57);
    const pFireRate = pCommon.children.find(c => (c.hash >>> 0) === 0xDD5C06D9);
    const pFireStrat = poisonWpn.children.find(c => (c.hash >>> 0) === 0x4124E600);
    assert.strictEqual(getField(pFireRate, 0xA93AE235).data.toString('hex').toUpperCase(), float32ToHexLE(0.40));
    assert.strictEqual(getField(pFireRate, 0xAEB7FAE1).data.toString('hex').toUpperCase(), float32ToHexLE(150.0));
    assert.strictEqual(getField(pFireStrat, 0xB7C5172E).data.toString('hex').toUpperCase(), float32ToHexLE(1.20));
    console.log('[PASS] PoisonStrikeWeapon tuned: fBusyDuration=0.40s, iFireRate=150 RPM, fFireBurstTimespanOverride=1.20s');

    // 3c. ItemDescriptor Gadgets/Jetpack_NoFire
    const idbRoot = patchedTrees.get('databases\\generic\\itemdescriptor.ndb');
    const jpNoFireItem = findNbcfObjectsByHash(idbRoot, 0x59F2984F).find(o =>
      hasNbcfFieldMatch(o, 0x8EDB0295, id64ToHexLE('9015993000000001'))
    );
    assert(jpNoFireItem, 'Missing Gadgets/Jetpack_NoFire in patched itemdescriptor.ndb');

    // 3d. Medic & Triada Backpacks
    const bpRoot = patchedTrees.get('databases\\generic\\rpgbackpackdefinition.ndb');
    for (const [label, bid] of [['Medic', '9015275062337748'], ['Triada', '9015327812260798']]) {
      const bp = findNbcfObjectsByHash(bpRoot, 0x59F2984F).find(o => hasNbcfFieldMatch(o, 0x8EDB0295, id64ToHexLE(bid)));
      const ss = bp.children.find(c => (c.hash >>> 0) === 0x6177B1D1);
      assert.strictEqual(getField(ss, 0x604D9536).data.toString('hex').toUpperCase(), '01000000');
      assert.strictEqual(getField(ss, 0xD1CF061F).data.toString('hex').toUpperCase(), float32ToHexLE(30.0));
      assert.strictEqual(getField(ss, 0x6563D5F1).data.toString('hex').toUpperCase(), planHashHex);
      assert.strictEqual(
        getField(ss.children.find(c => (c.hash >>> 0) === 0x4B36BF11), 0x00C8E491).data.toString('hex').toUpperCase(),
        float32ToHexLE(30.0)
      );
      const passive = bp.children.find(c => (c.hash >>> 0) === 0xE9D59D81);
      assert(hasNbcfFieldMatch(passive.children.find(c => (c.hash >>> 0) === 0x3E1C833C), 0x5E237E06, 'F3F7EE48'), `${label} missing SelfRevive passive`);
      assert(hasNbcfFieldMatch(passive.children.find(c => (c.hash >>> 0) === 0x8CF76448), 0xBD865AD7, id64ToHexLE('9015993000000001')), `${label} missing Jetpack_NoFire`);
    }
    console.log('[PASS] Medic & Triada SuperSkill (30s + supremo_ultimate_buff), Self-Revive Passive, and No-Fire Air Jump verified');

    // 3d-2. Furioso (9015275065144486): full Medic parity while preserving vanilla flame Air Jump & 2.0s PostFx
    {
      const fur = findNbcfObjectsByHash(bpRoot, 0x59F2984F).find(o => hasNbcfFieldMatch(o, 0x8EDB0295, id64ToHexLE('9015275065144486')));
      assert(fur, 'Missing Furioso (9015275065144486) in patched rpgbackpackdefinition.ndb');
      const ss = fur.children.find(c => (c.hash >>> 0) === 0x6177B1D1);
      assert.strictEqual(getField(ss, 0x604D9536).data.toString('hex').toUpperCase(), '01000000');
      assert.strictEqual(getField(ss, 0xD1CF061F).data.toString('hex').toUpperCase(), float32ToHexLE(30.0));
      assert.strictEqual(getField(ss, 0x6563D5F1).data.toString('hex').toUpperCase(), planHashHex);
      assert.strictEqual(
        getField(ss.children.find(c => (c.hash >>> 0) === 0x4B36BF11), 0x00C8E491).data.toString('hex').toUpperCase(),
        float32ToHexLE(2.0),
        'Furioso PostFx duration must remain 2.0s to avoid 30s flame screen flash'
      );
      const passive = fur.children.find(c => (c.hash >>> 0) === 0xE9D59D81);
      assert(hasNbcfFieldMatch(passive.children.find(c => (c.hash >>> 0) === 0x3E1C833C), 0x5E237E06, 'F3F7EE48'), 'Furioso missing SelfRevive passive');
      assert(hasNbcfFieldMatch(passive.children.find(c => (c.hash >>> 0) === 0x8CF76448), 0xBD865AD7, id64ToHexLE('9015339878144484')), 'Furioso must preserve vanilla flame Jetpack (9015339878144484)');
      console.log('[PASS] Furioso SuperSkill (30s + supremo_ultimate_buff + 2.0s PostFx), Self-Revive Passive, and vanilla flame Air Jump (9015339878144484) verified');
    }

    // 3e. Medic, Triada & Furioso Skin Collections (29 unique items each, zero UnlockedByDefault modifications)
    const dbtRoot = patchedTrees.get('common.dbt.fcb');
    for (const [label, colId] of [['Medic', '9015398698331579'], ['Triada', '9015398807078347'], ['Furioso', '9015398697322509']]) {
      const colObj = findNbcfObjectsByHash(dbtRoot, 0xBB96607D).find(o => hasNbcfFieldMatch(o, 0x8EDB0295, id64ToHexLE(colId)));
      const list = colObj.children.find(c => (c.hash >>> 0) === 0xB31066E2).children;
      assert.strictEqual(list.length, 29, `${label} skin collection expected 29 items, got ${list.length}`);
      const ids = new Set(list.map(it => getField(it.children[0], 0xBD865AD7).data.toString('hex').toUpperCase()));
      assert.strictEqual(ids.size, 29, `${label} skin collection has duplicates!`);
    }
    assert(!replaceXmlTxt.includes('UnlockedByDefault'), 'Skin unlock states must remain untouched!');
    console.log('[PASS] Medic, Triador & Furioso look collections have 29 unique official skins & preserve vanilla unlock rules');

    // 3f. FCBConverter XML round-trip test on patched rpgbackpackdefinition.ndb (fast, small DB!)
    if (fs.existsSync(FCB_CONVERTER)) {
      fs.mkdirSync(SCRATCH_DIR, { recursive: true });
      const bpFcbPath = path.join(SCRATCH_DIR, 'bp_patched.fcb');
      const bpXmlPath = path.join(SCRATCH_DIR, 'bp_patched.converted.xml');
      fs.writeFileSync(bpFcbPath, serializeNbcf(bpRoot));
      execFileSync(FCB_CONVERTER, [`-source=${bpFcbPath}`], {
        cwd: SCRATCH_DIR,
        env: { ...process.env, DOTNET_ROLL_FORWARD: 'Major' },
        input: '',
        stdio: 'pipe',
      });
      const produced = fs.readdirSync(SCRATCH_DIR).find(f => f.endsWith('.xml'));
      assert(produced, 'FCBConverter did not emit .xml for patched rpgbackpackdefinition.ndb');
      const bpXml = fs.readFileSync(path.join(SCRATCH_DIR, produced), 'utf8');
      assert(
        bpXml.includes('supremo_ultimate_buff') &&
          bpXml.includes('flag_allowselfrevive') &&
          (bpXml.includes('9015993000000001') || bpXml.toUpperCase().includes(id64ToHexLE('9015993000000001'))),
        'Decompiled rpgbackpackdefinition XML missing expected fields'
      );
      console.log(`[PASS] FCBConverter decompiled patched rpgbackpackdefinition.ndb cleanly (${(bpXml.length / 1024).toFixed(1)} KB XML)`);
    }

    console.log('\nALL SUPREMO OVERHAUL BASE .A3 CHECKS PASSED!');
  } finally {
    commonFat.close();
    instFat.close();
    fs.rmSync(SCRATCH_DIR, { recursive: true, force: true });
  }
}

if (require.main === module) {
  main();
}

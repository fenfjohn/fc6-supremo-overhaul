'use strict';

const fs = require('fs');
const path = require('path');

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
  getField,
} = require(path.join(TAKEDOWN_DIR, 'src', 'nbcf'));
const {
  createZipBuffer,
  crc32HexLE,
  id64ToHexLE,
  float32ToHexLE,
  stringToNullTermHex,
} = require(path.join(STUDIO_DIR, 'compiler', 'build_mod'));

const DIST_DIR = path.join(PROJECT_ROOT, 'dist');
const SCRATCH_DIR = path.join(PROJECT_ROOT, 'scratch');
const INSTALLER_DIR = process.env.FC6_INSTALLER_DIR ||
  path.join(STUDIO_DIR, 'tools', 'FCModInstaller', 'FCModInstaller', 'ModifiedFilesFC6');

const A3_FILENAME = 'SupremoOverhaul_Base.a3';
const MANIFEST_FILENAME = 'supremo_overhaul_base_manifest.json';

const BONUS_SERVICE_FULLNAME = 'BonusService:Bonus.BonusService';
const BONUS_CATEGORY_NAME = 'Tetra_Backpack_Supers';
const COMPOSITE_PLAN_NAME = 'supremo_ultimate_buff';
const COMPOSITE_PLAN_HASH_HEX = crc32HexLE(COMPOSITE_PLAN_NAME);

const MEDIC_BP_ID = '9015275062337748';
const TRIADA_BP_ID = '9015327812260798';
const FURIOSO_BP_ID = '9015275065144486';
const SELF_REVIVE_PLAN_NAME = 'flag_allowselfrevive';
const SELF_REVIVE_PLAN_HASH_HEX = 'F3F7EE48';

const NO_FIRE_JETPACK_ITEM_ID = '9015993000000001';
const NO_FIRE_TPL_NAME_FULL = 'GadgetProperties:FCX.Jetpack_NoFire';
const NO_FIRE_TPL_NAME_LOWER = 'gadgetproperties:fcx.jetpack_nofire';

const FURIOSO_IDS = new Set([
  '9015275065144486', // Fire_Propagator
  '9015555976633548', // LEM0020/Fire_Propagator_LEM0020
]);

const OTHER_AIRJUMP_BACKPACK_IDS = [
  '9015275065495359', // Exterminator
  '9015275064408347', // ThunderGod
  '9015327924521410', // Mobile_Shield_Tank
  '9015327923950609', // Hunter
  '9015327924946981', // Recon_Stealth
  '9015424845057945', // Explosive Sniper
  '9015424845023159', // Big Show
  '9015424845072775', // Headbanger
  '9015429287843129', // DLC/DLC_Vaas_Backpack
  '9015458812630724', // DLC/DLC_Pagan_Backpack
  '9015458812642079', // DLC/DLC_Joseph_Backpack
  '9015611525403033', // DLC/DLCY2_Backpack
];

const OFFICIAL_BACKPACK_LOOK_COLLECTIONS = [
  '9015398692758083', // Backpack_01_U (Exterminator)
  '9015398696282835', // Backpack_02_U (ThunderGod)
  '9015398697322509', // Backpack_03_U (Furioso)
  '9015398698331579', // Backpack_04_U (Medic)
  '9015398702310566', // Backpack_06_U (Fantasma)
  '9015398704363618', // Backpack_07_U (Gladiator)
  '9015398807078347', // Backpack_08_U (Triada)
];
const RUSSIAN_UTILITY_BELT_LOOK_ID = '9015555994048121';
const MEDIC_LOOK_COL_ID = '9015398698331579';
const TRIADA_LOOK_COL_ID = '9015398807078347';
const FURIOSO_LOOK_COL_ID = '9015398697322509';

const SPX_TARGETS = [
  {
    relBack:
      'ui\\zeta\\phoenix\\sources\\widgets\\gearselectgridsection_3d5d9d3b-1fd0-461c-a97f-9c3998a7c48e.spx',
    expectedCols: 5,
    expectedOldRows: 6,
    newRows: 99,
    toDatFiles: ['common.fat', 'worlds\\installpkg.fat'],
  },
  {
    relBack:
      'ui\\zeta\\phoenix\\sources\\widgets\\gearselectitemselection_4b41e416-4b72-4e22-88a0-3966e2df1e4c.spx',
    expectedCols: 4,
    expectedOldRows: 6,
    newRows: 99,
    toDatFiles: ['common.fat'],
  },
];

function ensureDir(dir) {
  fs.mkdirSync(dir, { recursive: true });
}

function escapeXml(str) {
  return String(str || '')
    .replace(/&/g, '&amp;')
    .replace(/</g, '&lt;')
    .replace(/>/g, '&gt;')
    .replace(/"/g, '&quot;');
}

function openVanillaFat(fatPath, datPath) {
  const bakPath = `${fatPath}.rtroBak`;
  if (fs.existsSync(bakPath)) {
    const raw = fs.readFileSync(bakPath);
    const fatOff = raw.indexOf('2TAF');
    if (fatOff >= 0) {
      const tmpDir = path.join(SCRATCH_DIR, 'vanilla_fats');
      ensureDir(tmpDir);
      const tmpFat = path.join(tmpDir, path.basename(fatPath));
      fs.writeFileSync(tmpFat, raw.subarray(fatOff));
      return new FatArchive(tmpFat, datPath);
    }
  }
  return new FatArchive(fatPath, datPath);
}

function readCStringField(node, hash) {
  const f = getField(node, hash);
  if (!f || f.data.length === 0) return '';
  const end = f.data[f.data.length - 1] === 0 ? f.data.length - 1 : f.data.length;
  return f.data.subarray(0, end).toString('utf8');
}

function readU64Field(node, hash) {
  const f = getField(node, hash);
  if (!f || f.data.length !== 8) return '0';
  return f.data.readBigUInt64LE(0).toString();
}

function collectTemplateNodes(node, out = []) {
  if ((node.hash >>> 0) === 0x6E167DD5 && getField(node, 0xC821B0C6)) {
    out.push(node);
    return out;
  }
  for (const ch of node.children || []) {
    collectTemplateNodes(ch, out);
  }
  return out;
}

function serializeNbcfNodeAsAddXml(node, indent) {
  const hashHex = (node.hash >>> 0).toString(16).toUpperCase().padStart(8, '0');
  if (node.fields.length === 0 && node.children.length === 0) {
    return `${indent}<object hash="${hashHex}" addNode="1" />`;
  }
  const lines = [`${indent}<object hash="${hashHex}" addNode="1">`];
  const inner = indent + '  ';
  for (const f of node.fields) {
    const fh = (f.hash >>> 0).toString(16).toUpperCase().padStart(8, '0');
    lines.push(
      `${inner}<field hash="${fh}" addNode="1" type="BinHex">${f.data.toString('hex').toUpperCase()}</field>`
    );
  }
  for (const ch of node.children) {
    lines.push(serializeNbcfNodeAsAddXml(ch, inner));
  }
  lines.push(`${indent}</object>`);
  return lines.join('\n');
}

function buildTemplatesBlocks(commonFat) {
  const not = parseNbcf(commonFat.readByPath('generated\\nomadobjecttemplates_rt.fcb'));
  const tpls = collectTemplateNodes(not.root);
  const byFullName = new Map();
  for (const t of tpls) {
    const fn = readCStringField(t, 0xC821B0C6);
    if (fn) byFullName.set(fn, t);
  }

  const blocks = [];

  // 1. Jetpack_NoFire template
  if (!byFullName.has('GadgetProperties:FCX.Jetpack')) {
    throw new Error('Missing GadgetProperties:FCX.Jetpack in generated\\nomadobjecttemplates_rt.fcb');
  }
  blocks.push(
`      <!-- Duplicate GadgetProperties:FCX.Jetpack -> GadgetProperties:FCX.Jetpack_NoFire (clean no-fire Air Jump) -->
      <object hash="6E167DD5">
        <primaryKey hash="C821B0C6" makeParentDuplicate="1">${stringToNullTermHex('GadgetProperties:FCX.Jetpack')}</primaryKey>
        <field hash="C821B0C6" type="BinHex">${stringToNullTermHex(NO_FIRE_TPL_NAME_FULL)}</field>
        <field hash="A7056326" type="BinHex">${stringToNullTermHex('Jetpack_NoFire')}</field>
        <object hash="10A99227">
          <field hash="86696B99" type="BinHex">00000000</field>
          <field hash="3B957ACB" type="BinHex">00000000</field>
          <object hash="B8B7BACE">
            <object hash="A1552EB7" clearNodeBeforeInsert="1">
              <object hash="2B4C676A" addNode="1">
                <field hash="BB569A5C" addNode="1" type="BinHex">00</field>
                <field hash="DFA2B671" addNode="1" type="BinHex">FFFFFFFF</field>
                <object hash="824A23BA" addNode="1">
                  <field hash="A974C027" addNode="1" type="BinHex">FFFFFFFF</field>
                  <field hash="3FED4FB6" addNode="1" type="BinHex">FFFFFFFFFFFFFFFF</field>
                  <field hash="41DEF689" addNode="1" type="BinHex">000000000000000000000000</field>
                  <field hash="6EEB3AEE" addNode="1" type="BinHex">000000000000000000000000</field>
                </object>
              </object>
            </object>
          </object>
          <object hash="39A7EC15">
            <field hash="561D06B4" type="BinHex">0000000000000000</field>
          </object>
          <object hash="2C3872D7">
            <field hash="75FBCDC9" type="BinHex">00000000</field>
            <field hash="F8186C6E" type="BinHex">00000000</field>
          </object>
        </object>
      </object>`
  );

  // 2. Composite BonusPlan: supremo_ultimate_buff (Gladiador + Furioso + Volta)
  const bonusTpl = byFullName.get(BONUS_SERVICE_FULLNAME);
  if (!bonusTpl) {
    throw new Error(`Missing ${BONUS_SERVICE_FULLNAME} in generated\\nomadobjecttemplates_rt.fcb`);
  }
  const catsContainer = bonusTpl.children.find(c => (c.hash >>> 0) === 0x75AE45B8);
  const superCat =
    catsContainer &&
    catsContainer.children.find(
      c => (c.hash >>> 0) === 0xFF3A7B97 && readCStringField(c, 0xA7056326) === BONUS_CATEGORY_NAME
    );
  if (!superCat) {
    throw new Error(`Missing BonusService category "${BONUS_CATEGORY_NAME}"`);
  }
  const plansContainer = superCat.children.find(c => (c.hash >>> 0) === 0x3E1C833C);
  if (!plansContainer) {
    throw new Error(`Missing BonusPlans (0x3E1C833C) in "${BONUS_CATEGORY_NAME}"`);
  }

  const sourcePlanSpecs = [
    { name: 'juggernaut', hashHex: '6B95A347' },
    { name: 'firebombplan', hashHex: '7611DD37' },
    { name: 'torreta', hashHex: '86A93701' },
  ];
  const mergedBonuses = [];
  const mergedAttrReport = [];

  for (const sp of sourcePlanSpecs) {
    const planNode = plansContainer.children.find(p => {
      const nf = getField(p, 0x5E237E06);
      return nf && nf.data.toString('hex').toUpperCase() === sp.hashHex;
    });
    if (!planNode) {
      throw new Error(`Missing vanilla BonusPlan "${sp.name}" (${sp.hashHex})`);
    }
    const innerPlan = planNode.children.find(c => (c.hash >>> 0) === 0x7D9E97B2);
    const bonusesObj = innerPlan && innerPlan.children.find(c => (c.hash >>> 0) === 0x4A88F64E);
    if (!bonusesObj) {
      throw new Error(`Missing Bonuses (0x4A88F64E) in "${sp.name}"`);
    }
    for (const item of bonusesObj.children) {
      if ((item.hash >>> 0) !== 0x5E59507E) continue;
      const attrF = getField(item, 0x5CDB3219);
      const attrId = attrF ? attrF.data.readInt32LE(0) : 0;
      if (attrId === 0) continue;
      const valF = getField(item, 0x1D775834);
      const valF32 = valF && valF.data.length === 4 ? valF.data.readFloatLE(0) : null;
      mergedBonuses.push(item);
      mergedAttrReport.push({ sourcePlan: sp.name, attrId, value: valF32 });
    }
  }

  if (mergedBonuses.length !== 10) {
    throw new Error(`Expected 10 merged Bonus entries (8 juggernaut + 1 firebombplan + 1 torreta), got ${mergedBonuses.length}`);
  }

  const bonusNodesXml = mergedBonuses
    .map(b => serializeNbcfNodeAsAddXml(b, '              '))
    .join('\n');

  blocks.push(
`      <!-- Add composite Supremo BonusPlan "${COMPOSITE_PLAN_NAME}" (Gladiator + Furioso + Volta, non-stacking refresh) -->
      <object hash="6E167DD5">
        <primaryKey hash="C821B0C6">${stringToNullTermHex(BONUS_SERVICE_FULLNAME)}</primaryKey>
        <object hash="75AE45B8">
          <object hash="FF3A7B97">
            <primaryKey hash="A7056326">${stringToNullTermHex(BONUS_CATEGORY_NAME)}</primaryKey>
            <object hash="3E1C833C">
              <object hash="7D9E97B2">
                <primaryKey hash="5E237E06" makeParentDuplicate="1">6B95A347</primaryKey>
                <field hash="5E237E06" type="BinHex">${COMPOSITE_PLAN_HASH_HEX}</field>
                <object hash="7D9E97B2">
                  <field hash="2D06EB93" type="BinHex">00</field>
                  <object hash="4A88F64E" clearNodeBeforeInsert="1">
${bonusNodesXml}
                  </object>
                </object>
              </object>
            </object>
          </object>
        </object>
      </object>`
  );

  // 3. CountersService: fDamageDuringReviveMultiplier = 0.0 across all 7 templates
  const countersTemplates = [];
  for (const [fullName, tpl] of [...byFullName.entries()].sort((a, b) => a[0].localeCompare(b[0]))) {
    if (!/^CountersService:/i.test(fullName)) continue;
    const n1 = tpl.children.find(c => (c.hash >>> 0) === 0xB96328AF);
    const n2 = n1 && n1.children.find(c => (c.hash >>> 0) === 0xC9762625);
    const fld = n2 && getField(n2, 0x405EF4A5);
    if (!fld) {
      throw new Error(`Missing 0xB96328AF->0xC9762625->0x405EF4A5 on "${fullName}"`);
    }
    const oldVal = fld.data.readFloatLE(0);
    blocks.push(
`      <!-- ${escapeXml(fullName)}: fDamageDuringReviveMultiplier ${oldVal} -> 0.0 -->
      <object hash="6E167DD5">
        <primaryKey hash="C821B0C6">${stringToNullTermHex(fullName)}</primaryKey>
        <object hash="B96328AF">
          <object hash="C9762625">
            <field hash="405EF4A5" type="BinHex">${float32ToHexLE(0.0)}</field>
          </object>
        </object>
      </object>`
    );
    countersTemplates.push({ fullName, oldDamageDuringReviveMultiplier: oldVal, newValue: 0.0 });
  }
  if (countersTemplates.length !== 7) {
    throw new Error(`Expected 7 CountersService templates, found ${countersTemplates.length}`);
  }

  // 4. ReviveService: 0s self-revive cooldown, 0x reviving damage factor, 6.0s post-revive invul, 100m water depth
  const reviveTemplates = [];
  for (const [fullName, tpl] of [...byFullName.entries()].sort((a, b) => a[0].localeCompare(b[0]))) {
    if (!/^ReviveService:/i.test(fullName)) continue;
    const requiredFields = [
      { hash: 0x606575FF, name: 'fSelfReviveCooldownTime', newVal: 0.0 },
      { hash: 0xDF395062, name: 'fDamageModifierFactorReviving', newVal: 0.0 },
      { hash: 0x2E3911EB, name: 'fInvincibleTimePostRevived', newVal: 6.0 },
      { hash: 0x893FCED3, name: 'fMaxWaterDepthForRevive', newVal: 100.0 },
    ];
    const oldValues = {};
    const fieldXml = [];
    for (const rf of requiredFields) {
      const f = getField(tpl, rf.hash);
      if (!f) {
        throw new Error(`Missing field 0x${rf.hash.toString(16).toUpperCase()} (${rf.name}) on "${fullName}"`);
      }
      oldValues[rf.name] = f.data.readFloatLE(0);
      const hHex = rf.hash.toString(16).toUpperCase().padStart(8, '0');
      fieldXml.push(`        <field hash="${hHex}" type="BinHex">${float32ToHexLE(rf.newVal)}</field>`);
    }
    blocks.push(
`      <!-- ${escapeXml(fullName)}: SelfRevive CD=0, ReviveDmg=0, PostReviveInvul=6s, WaterDepth=100m -->
      <object hash="6E167DD5">
        <primaryKey hash="C821B0C6">${stringToNullTermHex(fullName)}</primaryKey>
${fieldXml.join('\n')}
      </object>`
    );
    reviveTemplates.push({ fullName, oldValues });
  }
  if (reviveTemplates.length !== 5) {
    throw new Error(`Expected 5 ReviveService templates, found ${reviveTemplates.length}`);
  }

  // 5. WeaponProperties:FC6.PoisonStrikeWeapon: compress burst cadence to finish cleanly inside Medic 3.233s window
  const poisonTplName = 'WeaponProperties:FC6.PoisonStrikeWeapon';
  const poisonTpl = byFullName.get(poisonTplName);
  if (!poisonTpl) {
    throw new Error(`Missing "${poisonTplName}" in generated\\nomadobjecttemplates_rt.fcb`);
  }
  const poisonCommon = poisonTpl.children.find(c => (c.hash >>> 0) === 0xFC33DE57);
  const poisonFireRate = poisonCommon && poisonCommon.children.find(c => (c.hash >>> 0) === 0xDD5C06D9);
  const poisonFireStrat = poisonTpl.children.find(c => (c.hash >>> 0) === 0x4124E600);
  const busyFld = poisonFireRate && getField(poisonFireRate, 0xA93AE235);
  const rpmFld = poisonFireRate && getField(poisonFireRate, 0xAEB7FAE1);
  const spanFld = poisonFireStrat && getField(poisonFireStrat, 0xB7C5172E);
  if (!busyFld || !rpmFld || !spanFld) {
    throw new Error(`Missing expected FireRate/FireStrategy fields on "${poisonTplName}"`);
  }
  const poisonStrikeTuning = {
    template: poisonTplName,
    oldBusyDuration: busyFld.data.readFloatLE(0),
    newBusyDuration: 0.40,
    oldFireRateFloat: rpmFld.data.readFloatLE(0),
    newFireRateFloat: 150.0,
    oldBurstTimespanOverride: spanFld.data.readFloatLE(0),
    newBurstTimespanOverride: 1.20,
  };
  blocks.push(
`      <!-- ${escapeXml(poisonTplName)}: fBusyDuration 0.666->0.40s, iFireRate 125->150 RPM, fFireBurstTimespanOverride 2.0->1.20s -->
      <object hash="6E167DD5">
        <primaryKey hash="C821B0C6">${stringToNullTermHex(poisonTplName)}</primaryKey>
        <object hash="FC33DE57">
          <object hash="DD5C06D9">
            <field hash="A93AE235" type="BinHex">${float32ToHexLE(0.40)}</field>
            <field hash="AEB7FAE1" type="BinHex">${float32ToHexLE(150.0)}</field>
          </object>
        </object>
        <object hash="4124E600">
          <field hash="B7C5172E" type="BinHex">${float32ToHexLE(1.20)}</field>
        </object>
      </object>`
  );

  return {
    blocks,
    mergedAttrReport,
    countersTemplates,
    reviveTemplates,
    poisonStrikeTuning,
  };
}

function buildJetpackNoFirePassiveBlock(noFireItemIdHex) {
  return `        <object hash="E9D59D81">
          <object hash="8CF76448">
            <field hash="D1CF061F" type="BinHex">${float32ToHexLE(0.30)}</field>
            <field hash="6A287387" type="BinHex">00000000</field>
            <field hash="9678E3D6" type="BinHex">03000000</field>
            <object hash="3CD4EDF9">
              <field hash="BD865AD7" type="BinHex">${noFireItemIdHex}</field>
            </object>
            <object hash="27154E8F">
              <field hash="E093A540" type="BinHex">01000000</field>
              <field hash="7955E927" type="BinHex">0000A041</field>
            </object>
            <object hash="D9BC1991">
              <field hash="652A170B" type="BinHex">E158EEC4</field>
              <field hash="462B3068" type="BinHex">0C000000</field>
            </object>
          </object>
        </object>`;
}

function buildBackpackDefinitionBlocks(commonFat) {
  const bpb = parseNbcf(commonFat.readByPath('databases\\generic\\rpgbackpackdefinition.ndb'));
  const bpDefs = bpb.root.children[0].children;
  const byId = new Map();
  for (const bp of bpDefs) {
    byId.set(readU64Field(bp, 0x8EDB0295), bp);
  }

  const noFireItemIdHex = id64ToHexLE(NO_FIRE_JETPACK_ITEM_ID);
  const duration30Hex = float32ToHexLE(30.0);
  const planStrHex = stringToNullTermHex(COMPOSITE_PLAN_NAME);
  const selfReviveStrHex = stringToNullTermHex(SELF_REVIVE_PLAN_NAME);

  const blocks = [];
  const manifest = [];

  // 1. Medic (9015275062337748) & Triada (9015327812260798):
  //    Combine SuperSkill (30s + supremo_ultimate_buff) and Passive (flag_allowselfrevive + Jetpack_NoFire) into ONE block per ID.
  for (const bpId of [MEDIC_BP_ID, TRIADA_BP_ID]) {
    const bp = byId.get(bpId);
    if (!bp) {
      throw new Error(`Missing backpack definition ${bpId} in rpgbackpackdefinition.ndb`);
    }
    const nm = readCStringField(bp, 0xD91FFFD3);
    const ss = bp.children.find(c => (c.hash >>> 0) === 0x6177B1D1);
    const postFx = ss && ss.children.find(c => (c.hash >>> 0) === 0x4B36BF11);
    if (!ss || !postFx || !getField(ss, 0xD1CF061F) || !getField(ss, 0x604D9536) || !getField(postFx, 0x00C8E491)) {
      throw new Error(`Unexpected SuperSkill layout on ${nm} (${bpId})`);
    }
    if (getField(ss, 0xF999DC6B) || getField(ss, 0x6563D5F1)) {
      throw new Error(`Unexpected existing sBonusPlan fields on ${nm} (${bpId})`);
    }

    const isTriada = bpId === TRIADA_BP_ID;
    const passiveBlock = isTriada
      ? `        <object hash="E9D59D81">
          <object hash="3E1C833C" clearNodeBeforeInsert="1">
            <object hash="7D9E97B2" addNode="1">
              <field hash="595D0033" addNode="1" type="BinHex">${selfReviveStrHex}</field>
              <field hash="5E237E06" addNode="1" type="BinHex">${SELF_REVIVE_PLAN_HASH_HEX}</field>
            </object>
            <object hash="7D9E97B2" addNode="1">
              <field hash="5E237E06" addNode="1" type="BinHex">FFFFFFFF</field>
            </object>
            <object hash="7D9E97B2" addNode="1">
              <field hash="5E237E06" addNode="1" type="BinHex">FFFFFFFF</field>
            </object>
          </object>
          <object hash="8CF76448">
            <field hash="D1CF061F" type="BinHex">${float32ToHexLE(0.30)}</field>
            <field hash="6A287387" type="BinHex">00000000</field>
            <field hash="9678E3D6" type="BinHex">03000000</field>
            <object hash="3CD4EDF9">
              <field hash="BD865AD7" type="BinHex">${noFireItemIdHex}</field>
            </object>
            <object hash="27154E8F">
              <field hash="E093A540" type="BinHex">01000000</field>
              <field hash="7955E927" type="BinHex">0000A041</field>
            </object>
            <object hash="D9BC1991">
              <field hash="652A170B" type="BinHex">E158EEC4</field>
              <field hash="462B3068" type="BinHex">0C000000</field>
            </object>
          </object>
        </object>`
      : buildJetpackNoFirePassiveBlock(noFireItemIdHex);

    blocks.push(
`      <!-- ${escapeXml(nm)} (${bpId}): 30s composite buff "${COMPOSITE_PLAN_NAME}" + Self-Revive + No-Fire Air Jump -->
      <object hash="59F2984F">
        <primaryKey hash="8EDB0295">${id64ToHexLE(bpId)}</primaryKey>
        <object hash="6177B1D1">
          <field hash="604D9536" type="BinHex">01000000</field>
          <field hash="D1CF061F" type="BinHex">${duration30Hex}</field>
          <field hash="F999DC6B" addNode="1" type="BinHex">${planStrHex}</field>
          <field hash="6563D5F1" addNode="1" type="BinHex">${COMPOSITE_PLAN_HASH_HEX}</field>
          <object hash="4B36BF11">
            <field hash="00C8E491" type="BinHex">${duration30Hex}</field>
          </object>
        </object>
${passiveBlock}
      </object>`
    );

    manifest.push({
      id: bpId,
      name: nm,
      mode: 'CompositeBuff_SelfRevive_NoFireAirJump',
      superDuration: 30.0,
      bonusPlan: COMPOSITE_PLAN_NAME,
      addedSelfRevivePassive: isTriada,
      airJumpItemId: NO_FIRE_JETPACK_ITEM_ID,
    });
  }

  // 2. Player Furioso (9015275065144486): full Medic parity (30s composite buff + Self-Revive),
  //    preserving vanilla flame Air Jump (9015339878144484) and 2.0s PostFx duration.
  //    LEM0020 variant (9015555976633548) stays untouched.
  for (const id of FURIOSO_IDS) {
    const bp = byId.get(id);
    if (!bp) throw new Error(`Missing Furioso backpack ${id}`);
    const nm = readCStringField(bp, 0xD91FFFD3);
    if (id === FURIOSO_BP_ID) {
      const ss = bp.children.find(c => (c.hash >>> 0) === 0x6177B1D1);
      if (
        !ss ||
        !getField(ss, 0xD1CF061F) ||
        !getField(ss, 0xF999DC6B) ||
        !getField(ss, 0x6563D5F1)
      ) {
        throw new Error(`Unexpected SuperSkill layout on Furioso (${id})`);
      }
      blocks.push(
`      <!-- ${escapeXml(nm)} (${id}): 30s composite buff "${COMPOSITE_PLAN_NAME}" + Self-Revive; preserves vanilla flame Air Jump (9015339878144484) & 2.0s PostFx -->
      <object hash="59F2984F">
        <primaryKey hash="8EDB0295">${id64ToHexLE(id)}</primaryKey>
        <object hash="6177B1D1">
          <field hash="D1CF061F" type="BinHex">${duration30Hex}</field>
          <field hash="F999DC6B" type="BinHex">${planStrHex}</field>
          <field hash="6563D5F1" type="BinHex">${COMPOSITE_PLAN_HASH_HEX}</field>
        </object>
        <object hash="E9D59D81">
          <object hash="3E1C833C" clearNodeBeforeInsert="1">
            <object hash="7D9E97B2" addNode="1">
              <field hash="595D0033" addNode="1" type="BinHex">${selfReviveStrHex}</field>
              <field hash="5E237E06" addNode="1" type="BinHex">${SELF_REVIVE_PLAN_HASH_HEX}</field>
            </object>
            <object hash="7D9E97B2" addNode="1">
              <field hash="5E237E06" addNode="1" type="BinHex">FFFFFFFF</field>
            </object>
            <object hash="7D9E97B2" addNode="1">
              <field hash="5E237E06" addNode="1" type="BinHex">FFFFFFFF</field>
            </object>
          </object>
        </object>
      </object>`
      );
      manifest.push({
        id,
        name: nm,
        mode: 'Furioso_FullMedicParity_VanillaFlameAirJump',
        superDuration: 30.0,
        bonusPlan: COMPOSITE_PLAN_NAME,
        addedSelfRevivePassive: true,
        airJumpDuration: 0.30,
        airJumpItemId: '9015339878144484',
      });
    } else {
      manifest.push({
        id,
        name: nm,
        mode: 'Furioso_VanillaDurationWithFire',
        airJumpDuration: 0.30,
      });
    }
  }

  for (const id of OTHER_AIRJUMP_BACKPACK_IDS) {
    const bp = byId.get(id);
    if (!bp) throw new Error(`Missing backpack ${id} in rpgbackpackdefinition.ndb`);
    const nm = readCStringField(bp, 0xD91FFFD3);
    blocks.push(
`      <!-- ${escapeXml(nm)} (${id}): enable boosted No-Fire Air Jump (0.30s) -->
      <object hash="59F2984F">
        <primaryKey hash="8EDB0295">${id64ToHexLE(id)}</primaryKey>
${buildJetpackNoFirePassiveBlock(noFireItemIdHex)}
      </object>`
    );
    manifest.push({
      id,
      name: nm,
      mode: 'AllSupremos_BoostedNoFire',
      airJumpDuration: 0.30,
      airJumpItemId: NO_FIRE_JETPACK_ITEM_ID,
    });
  }

  return { blocks, manifest };
}

function buildDbtAllSkinsBlocks(commonFat) {
  const dbt = parseNbcf(commonFat.readByPath('common.dbt.fcb'));
  const items = dbt.root.children[0].children;
  const byId = new Map();
  for (const it of items) {
    const id = readU64Field(it, 0x8EDB0295);
    if (id !== '0') byId.set(id, it);
  }

  // Collect all 29 official named Backpack looks (7 Supremos x 4 + Russian Utility Belt)
  const officialLookIds = [];
  for (const colId of OFFICIAL_BACKPACK_LOOK_COLLECTIONS) {
    const colEntry = byId.get(colId);
    if (!colEntry) {
      throw new Error(`Missing official backpack look collection ${colId} in common.dbt.fcb`);
    }
    const listObj = colEntry.children.find(c => (c.hash >>> 0) === 0xB31066E2);
    if (!listObj || listObj.children.length !== 4) {
      throw new Error(`Unexpected look collection ${colId} item count: ${listObj ? listObj.children.length : 0}`);
    }
    for (const wrapper of listObj.children) {
      const inner = wrapper.children[0];
      const lookId = inner ? readU64Field(inner, 0xBD865AD7) : '0';
      if (lookId === '0') {
        throw new Error(`Empty look ID inside collection ${colId}`);
      }
      if (!officialLookIds.includes(lookId)) {
        officialLookIds.push(lookId);
      }
    }
  }
  if (!byId.has(RUSSIAN_UTILITY_BELT_LOOK_ID)) {
    throw new Error(`Missing Russian Utility Belt look ${RUSSIAN_UTILITY_BELT_LOOK_ID}`);
  }
  if (!officialLookIds.includes(RUSSIAN_UTILITY_BELT_LOOK_ID)) {
    officialLookIds.push(RUSSIAN_UTILITY_BELT_LOOK_ID);
  }
  if (officialLookIds.length !== 29) {
    throw new Error(`Expected 29 official named backpack looks, got ${officialLookIds.length}`);
  }

  const dbtBlocks = [];
  const lookReport = [];

  for (const [label, colId] of [
    ['Medic_Backpack_04_U', MEDIC_LOOK_COL_ID],
    ['Triada_Backpack_08_U', TRIADA_LOOK_COL_ID],
    ['Furioso_Backpack_03_U', FURIOSO_LOOK_COL_ID],
  ]) {
    const colEntry = byId.get(colId);
    const listObj = colEntry.children.find(c => (c.hash >>> 0) === 0xB31066E2);
    const existingSet = new Set(
      listObj.children.map(w => readU64Field(w.children[0], 0xBD865AD7))
    );
    const missingIds = officialLookIds.filter(id => !existingSet.has(id));
    if (existingSet.size !== 4 || missingIds.length !== 25) {
      throw new Error(
        `Unexpected vanilla skin count on ${label} (${colId}): existing=${existingSet.size}, missing=${missingIds.length}`
      );
    }

    const addItemsXml = missingIds
      .map(
        id =>
`          <object hash="BF298A20" addNode="1">
            <object hash="BF298A20" addNode="1">
              <field hash="BD865AD7" addNode="1" type="BinHex">${id64ToHexLE(id)}</field>
            </object>
          </object>`
      )
      .join('\n');

    dbtBlocks.push(
`      <!-- Append ${missingIds.length} official named Supremo skins to ${label} (${colId}) preserving vanilla unlock rules -->
      <object hash="BB96607D">
        <primaryKey hash="8EDB0295">${id64ToHexLE(colId)}</primaryKey>
        <object hash="B31066E2">
${addItemsXml}
        </object>
      </object>`
    );

    lookReport.push({
      label,
      collectionId: colId,
      vanillaCount: existingSet.size,
      appendedCount: missingIds.length,
      finalCount: existingSet.size + missingIds.length,
    });
  }

  return { dbtBlocks, lookReport, officialLookIds };
}

function buildSpxGridPatches(commonFat, installFat) {
  const colTag = Buffer.from('d67e1e330008', 'hex');
  const rowTag = Buffer.from('e7d8e3350008', 'hex');
  const zipEntries = [];
  const pairBlocks = [];
  const spxReport = [];

  for (const spec of SPX_TARGETS) {
    const commonBuf = commonFat.readByPath(spec.relBack);
    if (spec.toDatFiles.includes('worlds\\installpkg.fat')) {
      const instBuf = installFat.readByPath(spec.relBack);
      if (!commonBuf.equals(instBuf)) {
        throw new Error(`Vanilla ${spec.relBack} differs between common.fat and worlds\\installpkg.fat`);
      }
    }

    const colIdx = commonBuf.indexOf(colTag);
    const rowIdx = commonBuf.indexOf(rowTag);
    if (colIdx === -1 || rowIdx === -1) {
      throw new Error(`Missing Phoenix CGrid col/row tags in ${spec.relBack}`);
    }
    if (commonBuf.indexOf(rowTag, rowIdx + rowTag.length) !== -1) {
      throw new Error(`Duplicate row property tag in ${spec.relBack}`);
    }

    const actualCols = commonBuf.readInt32LE(colIdx + colTag.length);
    const actualRows = commonBuf.readInt32LE(rowIdx + rowTag.length);
    if (actualCols !== spec.expectedCols || actualRows !== spec.expectedOldRows) {
      throw new Error(
        `Unexpected vanilla CGrid dimensions in ${spec.relBack}: ${actualCols}x${actualRows} (expected ${spec.expectedCols}x${spec.expectedOldRows})`
      );
    }

    const patchedBuf = Buffer.from(commonBuf);
    patchedBuf.writeInt32LE(spec.newRows, rowIdx + rowTag.length);

    const relSlash = spec.relBack.replace(/\\/g, '/');
    zipEntries.push({ name: relSlash, data: patchedBuf });

    const toDatXml = spec.toDatFiles
      .map(d => `        <ToDatFile>${escapeXml(d)}</ToDatFile>`)
      .join('\n');
    pairBlocks.push(
`    <Pair>
      <ToDatFiles>
${toDatXml}
      </ToDatFiles>
      <Source>${relSlash}</Source>
      <Target>${spec.relBack}</Target>
    </Pair>`
    );

    spxReport.push({
      path: spec.relBack,
      size: patchedBuf.length,
      rowOffset: rowIdx + rowTag.length,
      cols: actualCols,
      oldRows: actualRows,
      newRows: spec.newRows,
      oldCapacity: actualCols * actualRows,
      newCapacity: actualCols * spec.newRows,
      toDatFiles: spec.toDatFiles,
    });
  }

  return { zipEntries, pairBlocks, spxReport };
}

function main() {
  console.log('=== Building SupremoOverhaul_Base.a3 ===');
  const commonFat = openVanillaFat(COMMON_FAT, COMMON_DAT);
  const installFat = openVanillaFat(INSTALLPKG_FAT, INSTALLPKG_DAT);

  try {
    // Sanity check vanilla Gadgets/Jetpack binding before writing Jetpack_NoFire
    const idb = parseNbcf(commonFat.readByPath('databases\\generic\\itemdescriptor.ndb'));
    const jetpackItem = idb.root.children[0].children.find(
      it => readU64Field(it, 0x8EDB0295) === '9015339878144484'
    );
    if (!jetpackItem) {
      throw new Error('Missing Gadgets/Jetpack (9015339878144484) in itemdescriptor.ndb');
    }
    const jpData = jetpackItem.children.find(c => (c.hash >>> 0) === 0x452629B8);
    if (
      readCStringField(jpData, 0x24C71663) !== 'gadgetproperties:fcx.jetpack' ||
      getField(jpData, 0xE9137078).data.toString('hex').toUpperCase() !== crc32HexLE('gadgetproperties:fcx.jetpack')
    ) {
      throw new Error('Unexpected Gadgets/Jetpack template binding');
    }

    const tplRes = buildTemplatesBlocks(commonFat);
    const bpRes = buildBackpackDefinitionBlocks(commonFat);
    const dbtRes = buildDbtAllSkinsBlocks(commonFat);
    const spxRes = buildSpxGridPatches(commonFat, installFat);

    const noFireItemIdHex = id64ToHexLE(NO_FIRE_JETPACK_ITEM_ID);
    const noFireTplHashHex = crc32HexLE(NO_FIRE_TPL_NAME_LOWER);

    const infoXml =
`<?xml version="1.0" encoding="utf-8" standalone="yes"?>
<PackageInfo>
  <Games>
    <Game>FC6</Game>
  </Games>
  <DefaultInclude>true</DefaultInclude>
  <Name>Supremo Overhaul - Air Jump, Composite Buffs, Self-Revive and All Skins</Name>
  <Description>Replaces EnhancedAirJumpAllSupremos.a3. Grants boosted Air Jump (Furioso keeps vanilla flame trail; all 14 other player Supremos gain clean No-Fire Air Jump), adds a 30s non-stacking composite buff (Gladiador + Furioso + Volta) to Medic, Triador and Furioso, adds passive Self-Revive to Triador and Furioso, zeroes self-revive cooldown and damage taken while downed/reviving with 6.0s post-revive invulnerability, and lets Medic, Triador and Furioso equip all 29 official Supremo appearances (preserving vanilla skin unlock progression) with unlocked UI appearance grids.</Description>
  <OwnCategory>Supremo Gameplay</OwnCategory>
  <Author>FC6 Custom Mod Suite</Author>
  <Pairs>
${spxRes.pairBlocks.join('\n')}
  </Pairs>
</PackageInfo>
`;

    const infoReplaceXml =
`<?xml version="1.0" encoding="utf-8" standalone="yes"?>
<PackageInfoReplace>
  <Replaces>
    <Replace RequiredFile="databases\\generic\\statedatalibrary##statedatalibrary.ndb">
      <object hash="953D1D11">
        <object hash="45E9858D">
          <primaryKey hash="49BF3666">6F1D1C12</primaryKey>
          <object hash="0DC15C5D">
            <object hash="0DABF7A1">
              <field hash="5829CF1D" type="BinHex">${float32ToHexLE(600.0)}</field>
              <field hash="B99DD5AE" type="BinHex">${float32ToHexLE(32.0)}</field>
              <field hash="904B87E2" type="BinHex">${float32ToHexLE(2.5)}</field>
            </object>
          </object>
        </object>
      </object>
    </Replace>
    <Replace RequiredFile="generated\\nomadobjecttemplates_rt.fcb">
${tplRes.blocks.join('\n')}
    </Replace>
    <Replace RequiredFile="databases\\generic\\itemdescriptor.ndb">
      <!-- Duplicate Gadgets/Jetpack (9015339878144484) -> Gadgets/Jetpack_NoFire (${NO_FIRE_JETPACK_ITEM_ID}) -->
      <object hash="59F2984F">
        <primaryKey hash="8EDB0295" makeParentDuplicate="1">${id64ToHexLE('9015339878144484')}</primaryKey>
        <field hash="8EDB0295" type="BinHex">${noFireItemIdHex}</field>
        <field hash="D91FFFD3" type="BinHex">${stringToNullTermHex('Gadgets/Jetpack_NoFire')}</field>
        <object hash="452629B8">
          <field hash="24C71663" type="BinHex">${stringToNullTermHex(NO_FIRE_TPL_NAME_LOWER)}</field>
          <field hash="E9137078" type="BinHex">${noFireTplHashHex}</field>
        </object>
      </object>
    </Replace>
    <Replace RequiredFile="databases\\generic\\rpgbackpackdefinition.ndb">
${bpRes.blocks.join('\n')}
    </Replace>
    <Replace RequiredFile="common.dbt.fcb">
${dbtRes.dbtBlocks.join('\n')}
    </Replace>
  </Replaces>
</PackageInfoReplace>
`;

    const a3Buf = createZipBuffer([
      { name: 'info.xml', data: Buffer.from(infoXml, 'utf8') },
      { name: 'info_replace.xml', data: Buffer.from(infoReplaceXml, 'utf8') },
      ...spxRes.zipEntries,
    ]);

    ensureDir(DIST_DIR);
    ensureDir(INSTALLER_DIR);
    const distA3 = path.join(DIST_DIR, A3_FILENAME);
    const instA3 = path.join(INSTALLER_DIR, A3_FILENAME);
    fs.writeFileSync(distA3, a3Buf);
    fs.writeFileSync(instA3, a3Buf);

    const manifest = {
      builtAt: new Date().toISOString(),
      a3Filename: A3_FILENAME,
      a3SizeBytes: a3Buf.length,
      distPath: `dist/${A3_FILENAME}`,
      installerPath: `ModifiedFilesFC6/${A3_FILENAME}`,
      compositePlanName: COMPOSITE_PLAN_NAME,
      compositePlanHashHex: COMPOSITE_PLAN_HASH_HEX,
      mergedBonuses: tplRes.mergedAttrReport,
      countersTemplates: tplRes.countersTemplates,
      reviveTemplates: tplRes.reviveTemplates,
      poisonStrikeTuning: tplRes.poisonStrikeTuning,
      backpacks: bpRes.manifest,
      lookCollections: dbtRes.lookReport,
      officialLookIds: dbtRes.officialLookIds,
      spxGrids: spxRes.spxReport,
    };
    fs.writeFileSync(path.join(DIST_DIR, MANIFEST_FILENAME), JSON.stringify(manifest, null, 2), 'utf8');

    console.log(`[OK] Built ${A3_FILENAME} (${(a3Buf.length / 1024).toFixed(1)} KB)`);
    console.log(`     - Composite BonusPlan "${COMPOSITE_PLAN_NAME}" (${COMPOSITE_PLAN_HASH_HEX}): ${tplRes.mergedAttrReport.length} attributes`);
    console.log(`     - CountersService patched: ${tplRes.countersTemplates.length} templates`);
    console.log(`     - ReviveService patched: ${tplRes.reviveTemplates.length} templates`);
    console.log(
      `     - PoisonStrikeWeapon tuned: fBusyDuration=${tplRes.poisonStrikeTuning.newBusyDuration.toFixed(2)}s, ` +
      `iFireRate=${tplRes.poisonStrikeTuning.newFireRateFloat} RPM, fFireBurstTimespanOverride=${tplRes.poisonStrikeTuning.newBurstTimespanOverride.toFixed(2)}s`
    );
    console.log(`     - Backpacks updated: ${bpRes.manifest.length}`);
    console.log(`     - Official skins appended to Medic, Triador & Furioso collections: ${dbtRes.officialLookIds.length} total each`);
    console.log(`     - Phoenix .spx grids unlocked: ${spxRes.spxReport.map(s => `${path.basename(s.path)}(${s.cols}x${s.oldRows}->${s.newRows})`).join(', ')}`);
  } finally {
    commonFat.close();
    installFat.close();
    fs.rmSync(SCRATCH_DIR, { recursive: true, force: true });
  }
}

if (require.main === module) {
  main();
}

module.exports = { main };

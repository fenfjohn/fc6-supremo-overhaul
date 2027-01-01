'use strict';

const fs = require('fs');
const path = require('path');
const zlib = require('zlib');
const crypto = require('crypto');
const assert = require('assert');

const PROJECT_ROOT = path.resolve(__dirname, '..');
const STUDIO_DIR = process.env.FC6_STUDIO_DIR || path.resolve(PROJECT_ROOT, '..', 'fc6_gear_perk_studio');
const NEXUS_RELEASE_DIR = process.env.FC6_NEXUS_DIR || path.resolve(PROJECT_ROOT, '..', 'nexus_release');

const { createZipBuffer } = require(path.join(STUDIO_DIR, 'compiler', 'build_mod'));

const DIST_DIR = path.join(PROJECT_ROOT, 'dist');
const NATIVE_DIR = path.join(DIST_DIR, 'native');

const VERSION = '1.2.9';
const ROOT_FOLDER = `SupremoOverhaul_v${VERSION}`;
const ZIP_FILENAME = `SupremoOverhaul_v${VERSION}.zip`;
const BBCODE_FILENAME = 'mod7_supremo_overhaul_description.bbcode.txt';

const SRC_A3 = path.join(DIST_DIR, 'SupremoOverhaul_Base.a3');
const SRC_INSTALLER_A3 = path.join(
  process.env.FC6_INSTALLER_DIR || path.join(STUDIO_DIR, 'tools', 'FCModInstaller', 'FCModInstaller', 'ModifiedFilesFC6'),
  'SupremoOverhaul_Base.a3'
);
const SRC_PROXY_DLL = path.join(NATIVE_DIR, 'dinput8.dll');
const SRC_SUPREMO_DLL = path.join(NATIVE_DIR, 'fc6_supremo_overhaul.dll');
const SRC_SUPREMO_INI = path.join(NATIVE_DIR, 'fc6_supremo_overhaul.ini');

function sha256(buf) {
  return crypto.createHash('sha256').update(buf).digest('hex');
}

function readZipEntries(zipBuf) {
  const entries = new Map();
  let p = 0;
  while (p + 30 <= zipBuf.length && zipBuf.readUInt32LE(p) === 0x04034B50) {
    const flags = zipBuf.readUInt16LE(p + 6);
    const method = zipBuf.readUInt16LE(p + 8);
    const compSize = zipBuf.readUInt32LE(p + 18);
    const uncompSize = zipBuf.readUInt32LE(p + 22);
    const nameLen = zipBuf.readUInt16LE(p + 26);
    const extraLen = zipBuf.readUInt16LE(p + 28);
    const nameStart = p + 30;
    const name = zipBuf.subarray(nameStart, nameStart + nameLen).toString('utf8');
    const dataStart = nameStart + nameLen + extraLen;
    assert.strictEqual(flags & 0x0008, 0, `Unexpected data descriptor on ${name}`);
    const compData = zipBuf.subarray(dataStart, dataStart + compSize);
    let raw;
    if (method === 0) raw = Buffer.from(compData);
    else if (method === 8) raw = zlib.inflateRawSync(compData);
    else throw new Error(`Unsupported ZIP method ${method} on ${name}`);
    assert.strictEqual(raw.length, uncompSize, `Size mismatch for ${name}`);
    entries.set(name, raw);
    p = dataStart + compSize;
  }
  return entries;
}

function buildReadmeTxt() {
  return [
    '================================================================================',
    `  Far Cry 6 — Supremo Overhaul v${VERSION} (Air Jump, Composite Buffs,`,
    '  Médico 4-Pack Combo, Triador Overheal/AreaHeal & Priority Self-Revive)',
    `  《孤岛惊魂 6》破敌背包综合强化 v${VERSION}（全背包空中跳跃 / 30秒复合增益 /`,
    '  济世医四合一连携 / 三圣使者强化 / 最高优先级重伤自拉 / 全官方皮肤整合）',
    '================================================================================',
    '',
    'PACKAGE STRUCTURE / 压缩包结构：',
    `  ${ROOT_FOLDER}/`,
    '    1_Install_With_FC6ModInstaller/',
    '      SupremoOverhaul_Base.a3            <- Layer 1 (REQUIRED .a3 data & UI patch)',
    '    2_Optional_Copy_To_FarCry6_bin/',
    '      dinput8.dll                        <- Unified Steam + Ubisoft Connect multi-plugin proxy',
    '      fc6_supremo_overhaul.dll           <- Layer 2 (Native combo, cancel & revive logic)',
    '      fc6_supremo_overhaul.ini           <- Customizable INI settings (F11 hot-reload)',
    '    README_EN_CN.txt',
    '',
    '--------------------------------------------------------------------------------',
    '[ENGLISH] FEATURES & INSTALLATION',
    '--------------------------------------------------------------------------------',
    'Layer 1 — SupremoOverhaul_Base.a3 (Replaces EnhancedAirJumpAllSupremos.a3):',
    '  1. Boosted Air Jump for All Supremos: fMaxSpeed 15->32, fMaxAcceleration 250->600,',
    '     fMaxHeight 1.2->2.5, 0.30s vanilla duration. Furioso keeps flame trail;',
    '     all 14 other player Supremos gain clean No-Fire Air Jump.',
    '  2. 30s Non-Stacking Composite Buff (supremo_ultimate_buff) for Medic & Triador:',
    '     Combines Gladiador (juggernaut) + Furioso (firebombplan) + Volta (torreta).',
    '     Triador also gains passive Self-Revive (flag_allowselfrevive).',
    '  3. Priority Self-Revive & Downed Safety: Zeroed downed/revive damage multiplier,',
    '     0s self-revive cooldown, 6.0s post-revive invulnerability, 100m water revive.',
    '  4. Cross-Category Supremo Transmog (All 29 Official Skins): Freely replace',
    '     the skin of Medic & Triador with ANY skin from ANY Supremo category',
    '     (vanilla unlock progression preserved) + expanded 99-row appearance UI.',
    '  5. Compressed Fantasma PoisonStrike burst cadence (0.666s->0.40s busy, 2.0s->1.20s',
    '     burst span) so Medic salvo completes cleanly inside the 3.233s animation.',
    '',
    'Layer 2 — Optional Native DLL (dist/native -> <Far Cry 6>\\bin\\):',
    '  1. Medic 4-Pack Active Combo (Zero Truesight Filter):',
    '     At t=0.00s animation start, fires Exterminador 5 homing rockets (~1.00s burst)',
    '     followed cleanly by accelerated Fantasma 3-round poison salvo — finishing BEFORE',
    '     back-to-1P camera (2.733s) and anim end (3.233s). At t=0.90s ActivateSuper,',
    '     triggers Gladiador +200 overheal, Volta EMP shock, Furioso firebomb blast,',
    '     plus 30s AreaHeal & composite buff (3.0s self-damage immunity window).',
    '  2. Triador Enhanced Utility: Retains 30s Truesight + wall-pierce + composite buff,',
    '     plus +200 overheal and continuous 40 HP/s Medic AreaHeal + fire extinguish.',
    '  3. Refresh-Only & Safe Manual Cancel: Re-triggering refreshes duration without',
    '     stacking. Reads your custom Supremo key from remappings.xml automatically.',
    '     Pressing the Supremo key again after release (or LB+RB on controller) stops',
    '     active effects early. Protected during release animations & salvo so rapid',
    '     double-taps never cancel buffs prematurely (ProtectManualCancelDuringAnim = 1).',
    '  4. Highest-Priority Self-Revive (Anti-Instant-Death Bypass): Prevents',
    '     instant-death damage (self-explosion, fatal fall, vehicle explosion,',
    '     drowning/swimming, fire, hidden cooldowns) from bypassing the Medic/',
    '     Triador Self-Revive window, plus 3.0s downed invul & auto extinguish.',
    '     Strictly preserves scripted fatal QTEs & map DeathZones.',
    '  5. F11 Live INI Hot-Reload & Steam-Ready Multi-Plugin dinput8.dll:',
    '     Zero dependency on FC6 DLSS or ReShade; unified dinput8.dll auto-loads BOTH',
    '     peek_jump_drop_aim.dll (Peek & The Jump-Drop Aim) and fc6_supremo_overhaul.dll.',
    '     Works on BOTH Steam and Ubisoft Connect (replaces version.dll, which Steam',
    '     client preloads from System32).',
    '  6. Full Co-op Host + Client Adaptation (Requires Same Mod):',
    '     When both Host and Client install the same SupremoOverhaul files:',
    '     - Zero-lag local player filtering (CLocalPlayerManager prioritized).',
    '     - Auto self-heal of No-Fire Air Jump (9015993000000001) on Host, Client & SP.',
    '     - Client replicated Super triggers full Medic/Triador combos via',
    '       OnNetReplicatedSuperState; Host refreshes remote client duration.',
    '     - Client water/downed self-revive fallbacks route through official',
    '       TryStartSuper RPC; manual cancel preserves cooldown against late stop sync.',
    '     - Relaxed client MedicSalvo stage timeout (2.20s vs 1.50s SP/Host).',
    '  7. v1.2.3 — Cross-Build Dynamic AOB + Denuvo Section/Thunk Fix:',
    '     - Fixed Steam 2023 (0x644BBD74) 60s timeout: selects main game code section',
    '       (VA=0x1000 / pure RX) instead of relying on Denuvo-randomized .debug$P name',
    '       (which accidentally scanned the 380 MB RWX .xdata VM section on Steam).',
    '     - Guard/NOACCESS-safe coalesced MBI chunk scanning during startup AOB search',
    '       and Denuvo VM 0xE9 thunk tolerance on GetInventoryFromBackpack.',
    '     - Unified multi-plugin dinput8.dll (exact same binary shipped in',
    '       PeekAndJumpDropAim v1.0.13; extract order irrelevant; works on BOTH Steam',
    '       and Ubisoft Connect; fast-path on 0x6824D119, dynamic AOB on 0x644BBD74).',
    '  8. v1.2.4 — Fixed Zombie Pocket Deadlock for No-Fire Air Jump:',
    '     - Fixed all non-Furioso Supremos (Medic, Triador, etc.) losing Air Jump when',
    '       a desynced save/co-op session left Jetpack_NoFire (9015993000000001) stuck',
    '       in pockets[20][0] while missing from the CInventoryComponent item map (+0x1F8),',
    '       deadlocking RemoveItem, AddItem, and EquipPassiveGadget.',
    '     - InspectAndHealBackpackPassive now inspects inv+0x1F8 vs pockets and slot 0x14',
    '       on bind/switch (cold path, 0 FPS cost) and inserts the missing item map entry',
    '       directly via official AddItemToMap (vt+0x168) before equipping.',
    '  9. v1.2.5 — Furioso Full Medic Parity (Flame Air Jump Preserved):',
    '     - Furioso (9015275065144486) now receives ALL Medic effects in both Layer 1',
    '       and Layer 2: 30s composite buff (supremo_ultimate_buff), passive Self-Revive',
    '       (flag_allowselfrevive), all 29 official skins, 30s continuous 40 HP/s AreaHeal',
    '       & fire extinguish, Gladiador +200 overheal, Volta EMP pulse, t=0.00s',
    '       Exterminador 5 rockets -> Fantasma 3-round poison salvo, and 3.0s self-damage',
    '       immunity (retains vanilla Firebomb blast without double-firing & keeps 2.0s',
    '       PostFx duration).',
    '     - Strictly preserves Furioso vanilla flame Air Jump (9015339878144484) with',
    '       boosted speed (32), acceleration (600), and height (2.5).',
    '  10. v1.2.6 — Fixed Downed-State Softlock When Pressing Supremo Immediately:',
    '     - Fixed pressing the Supremo key right after entering Downed state causing the',
    '       player to revive to alive HP while remaining permanently stuck in CStateDown',
    '       (unable to move):',
    '       * On land, stopped premature 0.30s StartSuper fallback and respected',
    '         knockdown entry (CStateDown entering tag 0x3B) and permission flags',
    '         (0x81 / 0x91); early presses now buffer and cleanly push vanilla trigger',
    '         0x75 once settled.',
    '       * Guarded direct RequestRevive fallback against active CStateSuper (0xF8)',
    '         (matching official Medic_v4) and cleared persistent trigger 0x75 before',
    '         any fallback revive so CStateDown -> CStateRevived is never blocked.',
    '       * Added cold-path post-revive watchdog (0.75s throttle, max 4 tries) that',
    '         clears 0x75 and pushes 0x7A if alive yet still trapped in CStateDown.',
    '       * Deferred MedicSalvo temporary weapon equip while inside CStateDown (0x3A).',
    '       * Fixed synchronous SP/Host double MedicCombo trigger & coop-client flag',
    '         pollution inside StartSuper -> OnNetReplicatedSuperState.',
    '  11. v1.2.7 — Preserve La Varita Magazine Ammo After Triador Ends:',
    '     - In vanilla FC6, La Varita switches from free TriadaAmmo back to BaseAmmo',
    '       when Triador ends and pulls from reserve SharedAmmo — clearing the clip to',
    '       0 whenever reserve ammo is 0 (0/0).',
    '     - Hooked CSuperAbilityHunterVision::Deactivate (cold path, 0 FPS impact) so',
    '       La Varita keeps its remaining Triador magazine rounds in Normal mode on',
    '       auto-expire or manual cancel (both equipped and holstered, SP/Host/Client).',
    '     - Configurable via [Triador] PreserveLaVaritaAmmo = 1 (enabled by default).',
    '  12. v1.2.8 — Auto-Repair Legacy & Bad-v1.4 Fishing Rod Mod Slots (Superseded):',
    '     - Initial CRpgGearGrid::InitOrReconcile hook prototype (fixed in v1.2.9).',
    '  13. NEW in v1.2.9 — Co-op Zero-Syscall Fishing Rod Save/Sync Repair Fix:',
    '     - Fixed two bugs found during v1.2.8 co-op performance auditing:',
    '       * Removed dead hook on CRpgGearGrid::InitOrReconcile (its sole caller zeroed',
    '         initParams+0x35) and replaced per-call VirtualQuery (VAD lock contention)',
    '         with direct 0-syscall L1 fast-path filtering.',
    '       * Now hooks CRpgGearGrid_ValidateGridDesc (0x2535540, SaveLoad) and',
    '         CRpgInventoryItem_Unpack (0x24f0800, Co-op net sync / purchase) — 15 hooks',
    '         / 81 dual-verified symbols — calling official ClearColumn + InitOrReconcile',
    '         with bKeepExistingColumns=1 to rebuild cols 3..6 cleanly on vanilla 3-slot,',
    '         legacy Rifle, and bad v1.4 saves while preserving top-row slots 0..2.',
    '       * Added rate-limited logging and [PerfAudit] fishGrid=<checks>(rep=<repairs>).',
    '     - Pair with ExpandedWeaponAndSupremoSlots.a3 v1.5 for new + existing saves.',
    '     - Configurable via [General] AutoRepairFishingRodSlots = 1 (enabled by default).',
    '',
    'Installation (English):',
    '  1. IMPORTANT: If upgrading from EnhancedAirJumpAllSupremos.a3, UNCHECK it in',
    '     FC6ModInstaller.exe first.',
    '  2. Copy 1_Install_With_FC6ModInstaller\\SupremoOverhaul_Base.a3 into your',
    '     FC6ModInstaller ModifiedFilesFC6\\ folder, check it, and click Install.',
    '     (Steam users: select steamapps\\common\\Far Cry 6\\bin\\FarCry6.exe in the',
    '      installer dialog, click Install ONLY, close it, then launch from Steam.)',
    '  3. (Optional / Full Experience) Copy all 3 files from',
    '     2_Optional_Copy_To_FarCry6_bin\\ (dinput8.dll, fc6_supremo_overhaul.dll,',
    '     fc6_supremo_overhaul.ini) into <Far Cry 6>\\bin\\ (and DELETE any old',
    '     version.dll from earlier releases to avoid duplicate proxy loaders).',
    '  4. Launch Far Cry 6 (via Steam for Steam Edition). Check fc6_mod_loader.log',
    '     and fc6_supremo_overhaul.log in bin\\ to verify loading. Press F11 in-game',
    '     to hot-reload fc6_supremo_overhaul.ini anytime.',
    '',
    '--------------------------------------------------------------------------------',
    '[简体中文] 功能亮点与安装方法',
    '--------------------------------------------------------------------------------',
    '第一层 — SupremoOverhaul_Base.a3（完全替代 EnhancedAirJumpAllSupremos.a3）：',
    '  1. 全破敌背包强化空中跳跃：最大速度 15->32、加速度 250->600、高度 1.2->2.5，',
    '     保持原版 0.30 秒推进手感；「狱炎人」保留火焰，其余 14 个背包为无火焰空跳。',
    '  2. 济世医 & 三圣使者获得 30 秒不可叠加综合增益（supremo_ultimate_buff）：',
    '     整合 角斗士 + 狱炎人 + 万伏雷 共 10 项属性；「三圣使者」同步追加重伤自拉被动。',
    '  3. 倒地与自拉安全强化：全 7 个 CountersService 与 5 个 ReviveService 模板调优',
    '     （自拉冷却 0 秒、倒地/起身期间免伤、自拉起身后 6 秒无敌、100 米深水可自拉）。',
    '  4. 全 29 套官方破敌背包外观跨类别自由幻化与 99 行 UI 格子解锁：',
    '     可以随意替换三圣背包和济世医背包的皮肤为任意类别背包的任意皮肤',
    '     （保留原版皮肤解锁条件）。',
    '  5. 毒幽灵连射周期优化：在 .a3 中将毒幽灵单轮耗时与连发周期压缩（0.40s/轮、',
    '     1.20s 连发窗口），确保在济世医 3.233 秒动作结束前全部射完。',
    '',
    '第二层 — 可选原生 DLL 增强包（放入 <Far Cry 6>\\bin\\）：',
    '  1. 济世医四合一极限连携（不触发三圣透视滤镜）：',
    '     按下激活键进入动作的 t=0.00s 瞬间即抢先装填发射 轰杀猩 5 发追踪火箭（等待',
    '     完整 1.00 秒防切枪打断），随后衔接发射 毒幽灵 3 轮毒气齐射，在 2.733 秒切回',
    '     第一人称及 3.233 秒动作结束前全部收尾；t=0.90s 激活帧同步释放 30 秒治疗光环',
    '     与综合 Buff、角斗士 +200 过量治疗、万伏雷 EMP 与狱炎人烈焰冲击波，并开启',
    '     3.0 秒防自伤免疫窗口。',
    '  2. 三圣使者辅助增强：保留 30 秒穿墙透视与穿墙射击 + 综合 Buff，同时附加',
    '     +200 过量治疗与 30 秒持续 40 HP/秒治疗灭火光环（不释放四合一攻击技）。',
    '  3. 仅刷新时间 & 动画期防误触手动取消：持续期间再次触发仅重置计时不叠加；',
    '     自动读取 remappings.xml 自定义背包按键，动画播完恢复操控后再按技能键（或手柄',
    '     LB+RB）可随时提前停止大招；默认开启 ProtectManualCancelDuringAnim = 1，全背包',
    '     释放动画与齐射期间自动屏蔽防误取消。',
    '  4. 最高优先级重伤自拉（防即死伤害绕过济世医复活窗口导致意外死亡）：',
    '     拦截自爆、坠亡、车辆殉爆、淹溺（含深水游泳）、燃烧与隐藏冷却跳过，强行保送',
    '     进入自拉倒地，并立即自动灭火+提供 3.0 秒倒地无敌；保留剧情 QTE 与越界死亡区。',
    '  5. F11 实时热重载 & Steam/Ubisoft 双平台通用多插件 dinput8.dll 代理：',
    '     不依赖 FC6 DLSS 或 ReShade，统一多插件 dinput8.dll 可同目录自动双加载',
    '     peek_jump_drop_aim.dll（自由探头与跳瞄）与 fc6_supremo_overhaul.dll',
    '     （取代会被 Steam 客户端抢先从 System32 加载而失效的旧版 version.dll）。',
    '  6. 联机主客双端全面适配（需双方安装相同模组）：',
    '     当房主与客机均安装完全相同的 SupremoOverhaul 文件时：',
    '     - 以 CLocalPlayerManager 为第一优先精准识别本地玩家，杜绝联机卡顿与错乱。',
    '     - 单机/主机/客机全端自动自愈无火推进器（9015993000000001），解决无法推进。',
    '     - 客机通过 OnNetReplicatedSuperState 完整触发济世医导弹/毒气/EMP/火焰组合技，',
    '       主机同步支持远端客机刷新持续时间（不触发主机本地组合技）。',
    '     - 客机水中自动自救与倒地兜底改走官方 TryStartSuper RPC；提前手动取消后自动',
    '       保护冷却时间不被延迟停止广播重置；客机齐射阶段超时放宽至 2.20s。',
    '  7. v1.2.3 — 修复 Steam 2023 构建 AOB 超时与 Denuvo 节名/跳转兼容：',
    '     - 修复 Steam 版（0x644BBD74）因 Denuvo 随机化节名导致误扫 380 MB RWX',
    '       .xdata 虚拟机段而 60s 超时的问题：现按 VA=0x1000 / 纯 RX 优先级定位主代码段。',
    '     - 启动期 AOB 扫描升级为合并可读 MBI 分段的安全扫描（免疫 guard/不可读页），',
    '       并对 GetInventoryFromBackpack 的 Denuvo VM 0xE9 跳转做跨版本容错。',
    '     - 统一多插件 dinput8.dll 与 PeekAndJumpDropAim v1.0.13 字节级完全一致，',
    '       支持 Steam 与 Ubisoft Connect 双平台（运行期热路径零性能开销）。',
    '  8. v1.2.4 — 根治非狱炎人背包无法推进（僵尸口袋项三方死锁）：',
    '     - 修复因联机/存档失步导致无火推进器（9015993000000001）残留在 pockets[20][0]',
    '       但缺失于物品映射表（inv+0x1F8）时，引发 RemoveItem / AddItem / EquipPassiveGadget',
    '       三方死锁、济世医等 14 个背包无法空跳且无火效果失效的问题。',
    '     - 冷路径（仅初次绑定/切换背包执行一次，零帧率损耗）现自动校验映射表与槽位 0x14，',
    '       遇到僵尸口袋残留直接调用官方 AddItemToMap (vt+0x168) 补建条目并重新装备，永久修复存档。',
    '  9. v1.2.5 — 狱炎人同步获得济世医全部效果（保留加强版带火喷气推进）：',
    '     - 狱炎人（9015275065144486）同步获得第一层与第二层全部济世医强化：30 秒综合增益',
    '       （supremo_ultimate_buff）、被动重伤自拉（flag_allowselfrevive）及最高优先级',
    '       自拉保护、全 29 套官方破敌背包皮肤幻化、30 秒持续 40 HP/s 治疗灭火光环、角斗士',
    '       +200 过量治疗、万伏雷 EMP、t=0.00s 起手轰杀猩 5 发追踪火箭 + 毒幽灵 3 轮毒气齐射、',
    '       3.0 秒防自伤免疫（保留原版烈焰冲击波不双发，保留 2.0s PostFx 避免长闪屏）。',
    '     - 完整保留狱炎人原版带火焰的喷气推进（9015339878144484）及高度 2.5 / 速度 32 /',
    '       加速度 600 等全部加强项，即使旧存档有残留也能直接使用全功能背包。',
    '  10. v1.2.6 — 修复刚倒地立刻按背包技能导致卡倒地无法移动软锁：',
    '     - 根治刚倒地瞬间按下背包键后已回血（lifeState=0）却永久滞留 CStateDown 无法移动的问题：',
    '       * 陆地不再 0.30s 过早强发 StartSuper，严格尊重倒地跌落过渡（0x3B）与动作权限',
    '         （0x81 / 0x91）；早按按键会在落地就绪后洁净补推原版触发器 0x75。',
    '       * 直接 RequestRevive 兜底严格对齐官方 Medic_v4（避开 CStateSuper 0xF8），且在所有',
    '         兜底复活前先 ClearTrigger(0x75)，防止持久触发器 0x75 阻塞 CStateDown -> CStateRevived。',
    '       * 新增冷路径防卡死看门狗（0.75s 节流、上限 4 次），存活仍滞留 CStateDown 时自动清 0x75 并补推 0x7A。',
    '       * 处于 CStateDown（0x3A）期间延后 MedicSalvo 临时武器切换，避免干扰状态机切换。',
    '       * 修复单机/主机 StartSuper 内部同步重入 OnNetReplicatedSuperState 导致的双发',
    '         MedicCombo 及误标客机状态问题。',
    '  11. v1.2.7 — 三圣技能结束保留魔法棒（La Varita）弹匣剩余弹药：',
    '     - 原版机制中，魔法棒在三圣期间使用不耗备弹的 TriadaAmmo，技能结束切回 BaseAmmo 时',
    '       仅从备用弹药 SharedAmmo 装填，当备弹为 0（0/0）时会被原版直接清空为 0。',
    '     - 新增冷路径钩子 CSuperAbilityHunterVision::Deactivate（零帧率损耗）：无论是自然到期',
    '       还是手动取消，手持或收起状态、单机/主机/客机均自动保留三圣弹匣内剩余弹药。',
    '     - 可通过 fc6_supremo_overhaul.ini 中 [Triador] PreserveLaVaritaAmmo = 1 开关（默认开启）。',
    '  12. v1.2.8 — 自动修复旧存档钓竿槽位原型（已在 v1.2.9 重构修复）。',
    '  13. v1.2.9 新增 — 联机零系统调用钓竿旧存档/同步修复（修复 v1.2.8 死代码与卡顿隐患）：',
    '     - 修复联机性能审计发现的两个缺陷：',
    '       * 移除 CRpgGearGrid::InitOrReconcile 无效钩子（唯一调用者固定将 +0x35 清零），',
    '         消除入口 VirtualQuery 引发的 VAD 树锁竞争，非钓竿物品 99.9%+ 路径 0 系统调用过滤。',
    '       * 改挂 CRpgGearGrid_ValidateGridDesc（0x2535540，读档校验）与',
    '         CRpgInventoryItem_Unpack（0x24f0800，联机同步解包/购买），共 15 Hook / 81 签名；',
    '         调用官方 ClearColumn + InitOrReconcile（bKeepExistingColumns=1），兼容修复',
    '         原版 3 槽旧存档、旧步枪槽位及 v1.4 异常槽位，完整保留上排 0..2 配件槽。',
    '       * 增加日志限流及 [PerfAudit] fishGrid=<检查数>(rep=<修复数>) 联机遥测计数。',
    '     - 需搭配 ExpandedWeaponAndSupremoSlots.a3 v1.5 使用（新旧存档均可直接正常改装）。',
    '     - 可通过 [General] AutoRepairFishingRodSlots = 1 开关（默认开启，支持 F11 热重载）。',
    '',
    '安装步骤（简体中文）：',
    '  1. 【重要】若此前安装过旧版 EnhancedAirJumpAllSupremos.a3，请先在',
    '     FCModInstaller 中取消勾选旧版。',
    '  2. 将 1_Install_With_FC6ModInstaller\\SupremoOverhaul_Base.a3 放入',
    '     FCModInstaller 的 ModifiedFilesFC6\\ 目录，勾选后点击 Install 安装。',
    '     【Steam 版提示】管理器弹窗请选择 steamapps\\common\\Far Cry 6\\bin\\FarCry6.exe，',
    '     然后点击左下角「W 安装模组」完成写入，关闭管理器直接从 Steam 启动游戏',
    '     （管理器自带“启动游戏”按钮对 Steam 版无效属正常现象）。',
    '  3. （强烈建议安装完整功能）将 2_Optional_Copy_To_FarCry6_bin\\ 下的 3 个文件',
    '     （dinput8.dll、fc6_supremo_overhaul.dll、fc6_supremo_overhaul.ini）复制到',
    '     游戏目录 <Far Cry 6>\\bin\\（与 FarCry6.exe 同级；若此前放过旧版 version.dll，',
    '     请删除旧版 version.dll）。',
    '  4. 从 Steam / Ubisoft Connect 启动游戏后，可查看 bin\\ 目录生成的',
    '     fc6_mod_loader.log 与 fc6_supremo_overhaul.log 确认加载状态；进游戏按 F11',
    '     可随时热重载 fc6_supremo_overhaul.ini 配置。',
    '',
    '卸载方法 / Uninstallation：',
    '  - 在 FCModInstaller 中取消勾选 SupremoOverhaul_Base.a3 后点 Install；',
    '  - 若还需继续使用 Peek & Jump-Drop Aim，只删除 bin\\ 下的 fc6_supremo_overhaul.*',
    '    并保留 dinput8.dll 即可；若全部卸载则连同 dinput8.dll 一并删除。',
    '',
  ].join('\r\n');
}

function buildBbcodeDescription() {
  return [
    `[size=5][b]Supremo Overhaul v${VERSION} — Air Jump, Composite Buffs, Médico Combo & Priority Self-Revive[/b][/size]`,
    `[size=4][b]《孤岛惊魂 6》破敌背包综合强化 v${VERSION}（全背包无火空跳 / 30秒复合Buff / 济世医四合一 / 最高优先级自拉 / 全皮肤整合）[/b][/size]`,
    '',
    '[line]',
    '[size=4][b]English Description[/b][/size]',
    '',
    '[b]Supremo Overhaul[/b] is a comprehensive two-layer rework of Far Cry 6 Supremo backpacks (built as the full successor to [i]Enhanced Air Jump for All Supremos[/i]): a standalone [code].a3[/code] gameplay/UI package plus an optional native C++ plugin ([code]fc6_supremo_overhaul.dll[/code]) with zero external dependencies.',
    '',
    '[b]Layer 1 — Included .a3 Patch ([code]SupremoOverhaul_Base.a3[/code]):[/b]',
    '[list]',
    '[*][b]Boosted Air Jump Across All 16 Player Supremos:[/b] [i]fMaxSpeed[/i] [b]15 -> 32[/b], [i]fMaxAcceleration[/i] [b]250 -> 600[/b], [i]fMaxHeight[/i] [b]1.2 -> 2.5[/b], keeping crisp [b]0.30s[/b] vanilla burst timing. Furioso retains its flame burst; all 14 other Supremos gain clean No-Fire Air Jump ([i]Gadgets/Jetpack_NoFire[/i]).',
    '[*][b]30s Non-Stacking Composite Buff on Médico & Triador:[/b] Merges Gladiador ([i]juggernaut[/i]), Furioso ([i]firebombplan[/i]), and Volta ([i]torreta[/i]) — 10 bonus attributes into a single 30s non-stacking buff ([i]supremo_ultimate_buff[/i]). Triador also gains passive Self-Revive ([i]flag_allowselfrevive[/i]).',
    '[*][b]Downed & Revive Hardening:[/b] Across all 7 [i]CountersService[/i] & 5 [i]ReviveService[/i] templates: 0.0x damage taken during revive/downed transition, 0s self-revive cooldown, 6.0s post-revive invulnerability, and 100m max water depth for revive.',
    '[*][b]Cross-Category Supremo Transmog (All 29 Official Appearances):[/b] Freely replace the skin of [b]Médico[/b] and [b]Triador[/b] with [b]any skin from any Supremo category[/b] (vanilla unlock requirements preserved) with Phoenix UI grid row limits unlocked (6 -> 99 rows).',
    '[*][b]PoisonStrike Salvo Tuning:[/b] Compresses Fantasma poison barrage cadence ([i]fBusyDuration[/i] [b]0.666s -> 0.40s[/b], [i]fFireBurstTimespanOverride[/i] [b]2.0s -> 1.20s[/b]) for tighter combo timing.',
    '[/list]',
    '',
    '[b]Layer 2 — Optional Native DLL ([code]fc6_supremo_overhaul.dll[/code] + [code]dinput8.dll[/code]):[/b]',
    '[list]',
    '[*][b]Médico 4-Pack Active Combo (Zero Truesight Filter):[/b] Fires Exterminador 5 homing rockets immediately at animation start ([b]t=0.00s[/b]) and switches cleanly after full burst completion ([b]1.00s[/b]) to the accelerated Fantasma 3-round poison salvo — completing everything [b]before the 2.733s back-to-1P camera & 3.233s animation end[/b]. At activation ([b]t=0.90s[/b]), grants 30s AreaHeal + composite buff, Gladiador +200 overheal, Volta EMP shock, Furioso firebomb blast, and a [b]3.0s[/b] self-damage immunity window.',
    '[*][b]Triador Enhanced Utility:[/b] Keeps 30s Truesight + wall-pierce + composite buff, and adds Gladiador +200 overheal + continuous 40 HP/s Medic AreaHeal & fire extinguish (without firing offensive salvos).',
    '[*][b]Refresh-Only Duration & Animation-Safe Manual Cancel:[/b] Re-triggering refreshes duration cleanly without stacking buffs. Automatically reads your custom Supremo key from [code]remappings.xml[/code]; press your Supremo key again (or [b]LB+RB[/b] on controller) to cancel early — protected automatically during full release animations and active salvo ([code]ProtectManualCancelDuringAnim = 1[/code]) so rapid double-taps never kill your buffs early.',
    '[*][b]Highest-Priority Self-Revive Override (Anti-Instant-Death Bypass):[/b] Prevents instant-death damage ([b]self-explosions/suicide, fatal falls, vehicle explosions, drowning/swimming, fire[/b], and hidden revive cooldowns) from bypassing the Médico/Triador Self-Revive window and causing unexpected death, while granting [b]3.0s[/b] downed DoT/follow-up invulnerability and auto fire extinguish. Strictly preserves scripted fatal QTEs & out-of-bounds DeathZones.',
    '[*][b]F11 Hot-Reload & Steam-Ready Multi-Plugin Loader:[/b] Edit [code]fc6_supremo_overhaul.ini[/code] and press [b]F11[/b] live in-game. Ships with a unified zero-dependency [code]dinput8.dll[/code] that works on both Steam and Ubisoft Connect and co-loads both [code]peek_jump_drop_aim.dll[/code] and [code]fc6_supremo_overhaul.dll[/code].',
    '[*][b]v1.2.3 — Steam 2023 Denuvo Section/Thunk Fix & Full Co-op Adaptation:[/b] Fixed Steam 2023 ([code]0x644BBD74[/code]) 60s AOB timeout by selecting the main game code section ([code]VA=0x1000[/code] / pure RX) instead of relying on Denuvo-randomized section names (preventing accidental scan of the 380 MB RWX [code].xdata[/code] VM section), added guard-page-safe MBI chunk scanning & Denuvo VM thunk tolerance, and kept unified [code]dinput8.dll[/code], 70 cross-build symbols, and full co-op host/client support.',
    '[*][b]v1.2.4 — Zombie Pocket Deadlock Fix for No-Fire Air Jump:[/b] Fixed all non-Furioso Supremos (Médico, Triador, etc.) losing Air Jump when [i]Jetpack_NoFire[/i] ([code]9015993000000001[/code]) was stranded in [code]pockets[20][0][/code] while missing from the inventory item map ([code]inv+0x1F8[/code]). On bind/switch (cold path, zero FPS impact), the DLL now detects the desync and repairs it via official [code]AddItemToMap (vt+0x168)[/code] before equipping, permanently healing the save.',
    '[*][b]v1.2.5 — Furioso Full Médico Parity (Flame Air Jump Preserved):[/b] Furioso ([code]9015275065144486[/code]) now inherits ALL Médico Layer 1 & Layer 2 features: 30s composite buff, passive Self-Revive + priority protection, all 29 official skins, 30s continuous 40 HP/s AreaHeal & fire extinguish, +200 overheal, EMP pulse, t=0.00s Exterminador rockets + Fantasma poison salvo, and 3.0s self-damage immunity (native Firebomb kept without double-firing; 2.0s PostFx preserved), while strictly preserving its boosted vanilla flame Air Jump ([code]9015339878144484[/code], speed 32 / accel 600 / height 2.5).',
    '[*][b]v1.2.6 — Fixed Downed-State Softlock on Early Supremo Press:[/b] Fixed pressing the Supremo key right after getting downed causing the player to regain HP while remaining stuck in [i]CStateDown[/i]. Stopped premature 0.30s land fallbacks, respected knockdown entry ([code]0x3B[/code]) & permissions ([code]0x81/0x91[/code]) with buffered trigger [code]0x75[/code] push once settled, cleared persistent [code]0x75[/code] before any fallback revive, guarded [i]RequestRevive[/i] against [i]CStateSuper[/i] ([code]0xF8[/code]), added a cold-path stuck-downed recovery watchdog, deferred [i]MedicSalvo[/i] equip during [i]CStateDown[/i], and fixed synchronous SP/Host double [i]MedicCombo[/i] firing.',
    '[*][b]v1.2.7 — Preserve La Varita Magazine Ammo After Triador Ends:[/b] When Triador ends (auto-expire or manual cancel), vanilla switches La Varita back to [i]BaseAmmo[/i] and reloads from reserve [i]SharedAmmo[/i] — clearing the clip to 0 when reserve ammo is 0. Cold-path hook [i]CSuperAbilityHunterVision::Deactivate[/i] (0 FPS impact) now preserves remaining Triador clip rounds in Normal mode for both equipped & holstered La Varita (SP/Host/Client; [code][Triador] PreserveLaVaritaAmmo = 1[/code]).',
    '[*][b]v1.2.9 — Co-op Zero-Syscall Fishing Rod Save/Sync Repair Fix (15 Hooks / 81 Symbols):[/b] Replaced the dead v1.2.8 [i]InitOrReconcile[/i] hook (and removed per-call [i]VirtualQuery[/i] VAD lock contention) with 0-syscall fast-path hooks on [i]CRpgGearGrid_ValidateGridDesc[/i] ([code]0x2535540[/code], SaveLoad) and [i]CRpgInventoryItem_Unpack[/i] ([code]0x24f0800[/code], co-op sync/purchase). Uses official [i]ClearColumn[/i] + [i]InitOrReconcile[/i] ([i]bKeepExistingColumns=1[/i]) to repair vanilla 3-slot, legacy Rifle, and bad v1.4 saves while preserving top-row slots 0..2, plus rate-limited logging & [i][PerfAudit] fishGrid[/i] telemetry. Pair with [i]ExpandedWeaponAndSupremoSlots.a3 v1.5[/i].',
    '[/list]',
    '',
    '[b]Installation:[/b]',
    '[list=1]',
    '[*][b]Upgrading from EnhancedAirJumpAllSupremos?[/b] Uncheck [code]EnhancedAirJumpAllSupremos.a3[/code] in [b]FC6ModInstaller.exe[/b] first.',
    '[*]Place [code]1_Install_With_FC6ModInstaller\\SupremoOverhaul_Base.a3[/code] into [code]ModifiedFilesFC6\\[/code], check it, and click [b]Install[/b]. (Steam users: close the installer after Install and launch normally from Steam.)',
    '[*](Optional / Recommended) Copy all 3 files from [code]2_Optional_Copy_To_FarCry6_bin\\[/code] ([code]dinput8.dll[/code], [code]fc6_supremo_overhaul.dll[/code], [code]fc6_supremo_overhaul.ini[/code]) to [code]<Far Cry 6>\\bin\\[/code]. Delete any legacy [code]version.dll[/code] from older releases.',
    '[/list]',
    '',
    '[line]',
    '[size=4][b]中文说明[/b][/size]',
    '',
    '[b]Supremo Overhaul[/b] 是针对《孤岛惊魂 6》破敌背包系统的全方面重构增强模组（完全替代旧版《全背包无火空中跳跃》），采用「独立基础 [code].a3[/code] 补丁包 + 零依赖可选原生 C++ DLL」双层架构设计。',
    '',
    '[b]第一层 — 基础数据与界面包（[code]SupremoOverhaul_Base.a3[/code]）：[/b]',
    '[list]',
    '[*][b]全 16 个玩家破敌背包强化空中跳跃：[/b]最大速度 [b]15 → 32[/b]、加速度 [b]250 → 600[/b]、高度 [b]1.2 → 2.5[/b]，保留原版干脆的 [b]0.30 秒[/b]推进手感；仅「狱炎人」保留火焰特效，其余 14 个背包全部升级为[b]无火焰空中跳跃[/b]。',
    '[*][b]济世医 & 三圣使者获得 30 秒不可叠加综合增益：[/b]合并「角斗士」+「狱炎人」+「万伏雷」共 10 项属性到统一的 30 秒不可叠加 Buff（[i]supremo_ultimate_buff[/i]）；「三圣使者」同时获得被动重伤自拉能力（[i]flag_allowselfrevive[/i]）。',
    '[*][b]自拉与倒地防护强化：[/b]统一调整全部 7 组 [i]CountersService[/i] 与 5 组 [i]ReviveService[/i] 模板：自拉冷却归零、倒地与起身过程免伤、自拉起身后 [b]6.0 秒[/b]无敌、深水自拉深度扩至 100 米。',
    '[*][b]全类别破敌背包外观自由幻化（全 29 套官方皮肤 + 99 行界面解锁）：[/b]可以随意替换「三圣」背包和「济世医」背包的皮肤为[b]任意类别背包的任意皮肤[/b]（严格保留原版解锁进度），并扩展皮肤菜单行数上限（6 → 99）。',
    '[*][b]毒幽灵连射周期压缩：[/b]将毒幽灵发射间隔由 0.666s 优化为 [b]0.40s[/b]、连发总窗口压缩至 [b]1.20s[/b]，确保在济世医动画结束前干净收尾。',
    '[/list]',
    '',
    '[b]第二层 — 可选原生 C++ DLL 增强层（[code]fc6_supremo_overhaul.dll[/code] + [code]dinput8.dll[/code]）：[/b]',
    '[list]',
    '[*][b]济世医四合一极限爆发（不触发三圣穿墙视野滤镜）：[/b]在济世医动画起手 [b]t=0.00s[/b] 瞬间即抢先装填发射「轰杀猩」5 发追踪火箭（等待完整 [b]1.00 秒[/b]防单槽切枪打断），紧接着衔接加速后的「毒幽灵」3 轮毒气齐射，在 [b]2.733s 切回第一人称及 3.233s 动作结束前全部射完[/b]；[b]t=0.90s[/b] 激活帧同步释放 30 秒治疗光环与综合 Buff、「角斗士」+200 过量治疗、「万伏雷」EMP 脉冲与「狱炎人」烈焰冲击波，并开启 [b]3.0 秒[/b]防自伤免疫窗口。',
    '[*][b]三圣使者辅助增强：[/b]保留 30 秒透视穿墙射击 + 综合 Buff，同时追加「角斗士」+200 过量治疗与持续 [b]40 HP/秒[/b]济世医治疗光环及灭火效果（不释放四合一攻击技）。',
    '[*][b]仅刷新时间 & 动画期防误触手动取消：[/b]技能激活期间再次触发仅重置计时而不叠加增益；自动读取 [code]remappings.xml[/code] 中的自定义背包按键，动画播完后再次按下技能键（或手柄 [b]LB+RB[/b]）可手动提前取消大招。默认开启 [code]ProtectManualCancelDuringAnim = 1[/code]，全破敌背包在释放动画及齐射期自动屏蔽手动取消，防止连按按键误消刚开的 Buff。',
    '[*][b]最高优先级重伤自拉保护（防即死伤害绕过济世医复活窗口导致意外死亡）：[/b]背包具备自拉被动且充能就绪时，[b]可以防止即死伤害绕过济世医（及三圣）复活窗口导致意外死亡[/b]（全面拦截[b]自爆、坠亡、车辆殉爆、淹溺[/b]、火焰与隐藏冷却跳过），保送进入自拉倒地并立即灭火+提供 [b]3.0 秒[/b]倒地抗补刀/抗 DoT 无敌；同时严格放行剧情 QTE 必死与越界死亡区。',
    '[*][b]F11 实时热重载 & Steam/Ubisoft 通用多插件代理：[/b]可随时修改 [code]fc6_supremo_overhaul.ini[/code] 后游戏内按 [b]F11[/b] 热重载；附带统一零依赖的 [code]dinput8.dll[/code]，完整支持 Steam 与 Ubisoft Connect 双平台并自动双加载 [code]peek_jump_drop_aim.dll[/code] 与 [code]fc6_supremo_overhaul.dll[/code]。',
    '[*][b]v1.2.3 — 修复 Steam 2023 Denuvo 节名/跳转与超时：[/b]修复 Steam 2023（[code]0x644BBD74[/code]）因 Denuvo 随机化节名误扫 380 MB RWX [code].xdata[/code] 段导致超时的问题，升级为 [code]VA=0x1000[/code]/纯 RX 主代码段定位 + 合并可读 MBI 安全扫描 + Denuvo VM 跳转容错；保留统一 [code]dinput8.dll[/code]、70 个跨版本符号与联机主客双端适配。',
    '[*][b]v1.2.4 — 修复非狱炎人背包无法推进（僵尸口袋项死锁）：[/b]修复无火推进器（[code]9015993000000001[/code]）在联机/存档失步后残留于 [code]pockets[20][0][/code] 但缺失于物品映射表（[code]inv+0x1F8[/code]）导致的 [code]RemoveItem / AddItem / EquipPassiveGadget[/code] 三方死锁；在冷路径（绑定/切背包时，零帧率损耗）自动调用官方 [code]AddItemToMap (vt+0x168)[/code] 补建条目并重新装备，彻底恢复全部非狱炎人背包的无火空跳。',
    '[*][b]v1.2.5 — 狱炎人同步获得济世医全部效果（保留加强版带火喷气）：[/b]狱炎人（[code]9015275065144486[/code]）同步获得 30 秒综合增益、被动重伤自拉及最高优先级自拉保护、全 29 套官方破敌背包皮肤幻化、30 秒持续 [b]40 HP/秒[/b]治疗灭火光环、角斗士 +200 过量治疗、万伏雷 EMP、t=0.00s 起手轰杀猩 5 发追踪火箭 + 毒幽灵 3 轮毒气齐射与 3.0 秒防自伤免疫（保留原版烈焰冲击波不双发及 2.0s PostFx），同时完整保留原版带火焰的喷气推进（[code]9015339878144484[/code]，速度 32 / 加速度 600 / 高度 2.5）。',
    '[*][b]v1.2.6 — 修复刚倒地立刻按背包技能导致卡倒地无法移动软锁：[/b]陆地不再 0.30s 过早强发 [i]StartSuper[/i]，严格尊重倒地过渡（[code]0x3B[/code]）与权限（[code]0x81/0x91[/code]）并在就绪后补推原版 [code]0x75[/code]；[i]RequestRevive[/i] 避开 [i]CStateSuper[/i]（[code]0xF8[/code]）且兜底复活前清除持久触发器 [code]0x75[/code]；新增存活滞留 [i]CStateDown[/i] 冷路径看门狗；倒地期间延后 [i]MedicSalvo[/i] 切枪；修复单机/主机 [i]StartSuper[/i] 同步重入导致的双发 [i]MedicCombo[/i] 及误标客机状态问题。',
    '[*][b]v1.2.7 — 三圣技能结束保留魔法棒（La Varita）弹匣剩余弹药：[/b]原版在三圣结束切回 [i]BaseAmmo[/i] 时仅从备弹 [i]SharedAmmo[/i] 装填，备弹为 0 时会清空弹匣；新增冷路径钩子 [i]CSuperAbilityHunterVision::Deactivate[/i]（零帧率损耗），自然到期或手动取消、手持或收起、单机/主机/客机均自动保留剩余弹药（默认开启 [code]PreserveLaVaritaAmmo = 1[/code]）。',
    '[*][b]v1.2.9 新增 — 联机零系统调用钓竿旧存档/同步修复（15 Hook / 81 签名）：[/b]修复 v1.2.8 审计发现的死代码（[i]InitOrReconcile[/i] 唯一调用者固定将 [code]+0x35[/code] 清零）与入口 [i]VirtualQuery[/i] VAD 树锁竞争隐患；改挂 [i]CRpgGearGrid_ValidateGridDesc[/i]（[code]0x2535540[/code]，读档校验）与 [i]CRpgInventoryItem_Unpack[/i]（[code]0x24f0800[/code]，联机同步/购买），99.9%+ 路径 0 系统调用过滤，调用官方 [i]ClearColumn[/i] + [i]InitOrReconcile[/i]（保留上排 0..2 槽位）修复原版 3 槽、旧步枪槽位及 v1.4 异常槽位，并新增限流日志与 [code][PerfAudit] fishGrid[/code] 计数。搭配 [i]ExpandedWeaponAndSupremoSlots.a3 v1.5[/i] 使用。',
    '[/list]',
    '',
    '[b]安装方法：[/b]',
    '[list=1]',
    '[*][b]从旧版升级请注意：[/b]请先在 [b]FC6ModInstaller.exe[/b] 中取消勾选旧版 [code]EnhancedAirJumpAllSupremos.a3[/code]。',
    '[*]将压缩包内 [code]1_Install_With_FC6ModInstaller\\SupremoOverhaul_Base.a3[/code] 放入管理器的 [code]ModifiedFilesFC6\\[/code] 目录，勾选后点击 [b]Install[/b] 安装（Steam 版只需点 Install，关闭管理器后从 Steam 正常启动游戏）。',
    '[*]（强烈建议安装完整功能）将 [code]2_Optional_Copy_To_FarCry6_bin\\[/code] 下的 3 个文件（[code]dinput8.dll[/code]、[code]fc6_supremo_overhaul.dll[/code]、[code]fc6_supremo_overhaul.ini[/code]）复制到《孤岛惊魂 6》的 [code]bin\\[/code] 目录（与 [code]FarCry6.exe[/code] 同级），并删除旧版 [code]version.dll[/code]。',
    '[/list]',
  ].join('\r\n');
}

function main() {
  console.log(`=== Packaging ${ZIP_FILENAME} ===`);

  for (const p of [SRC_A3, SRC_INSTALLER_A3, SRC_PROXY_DLL, SRC_SUPREMO_DLL, SRC_SUPREMO_INI]) {
    assert(fs.existsSync(p), `Missing required build artifact: ${p}`);
  }

  const bufA3 = fs.readFileSync(SRC_A3);
  const bufInstA3 = fs.readFileSync(SRC_INSTALLER_A3);
  assert(bufA3.equals(bufInstA3), 'dist SupremoOverhaul_Base.a3 differs from ModifiedFilesFC6 mirror!');

  const bufProxy = fs.readFileSync(SRC_PROXY_DLL);
  const bufDll = fs.readFileSync(SRC_SUPREMO_DLL);
  const bufIni = fs.readFileSync(SRC_SUPREMO_INI);
  const bufReadme = Buffer.from(buildReadmeTxt(), 'utf8');

  const expectedEntries = [
    { name: `${ROOT_FOLDER}/1_Install_With_FC6ModInstaller/SupremoOverhaul_Base.a3`, data: bufA3 },
    { name: `${ROOT_FOLDER}/2_Optional_Copy_To_FarCry6_bin/dinput8.dll`, data: bufProxy },
    { name: `${ROOT_FOLDER}/2_Optional_Copy_To_FarCry6_bin/fc6_supremo_overhaul.dll`, data: bufDll },
    { name: `${ROOT_FOLDER}/2_Optional_Copy_To_FarCry6_bin/fc6_supremo_overhaul.ini`, data: bufIni },
    { name: `${ROOT_FOLDER}/README_EN_CN.txt`, data: bufReadme },
  ];

  const zipBuf = createZipBuffer(expectedEntries);

  fs.mkdirSync(DIST_DIR, { recursive: true });
  fs.mkdirSync(NEXUS_RELEASE_DIR, { recursive: true });

  const outDistZip = path.join(DIST_DIR, ZIP_FILENAME);
  const outNexusZip = path.join(NEXUS_RELEASE_DIR, ZIP_FILENAME);
  const outBbcode = path.join(NEXUS_RELEASE_DIR, BBCODE_FILENAME);

  fs.writeFileSync(outDistZip, zipBuf);
  fs.writeFileSync(outNexusZip, zipBuf);
  fs.writeFileSync(outBbcode, buildBbcodeDescription(), 'utf8');

  // Round-trip ZIP verification on BOTH output files
  const zipReadDist = fs.readFileSync(outDistZip);
  const zipReadNexus = fs.readFileSync(outNexusZip);
  assert(zipReadDist.equals(zipReadNexus), 'dist ZIP and nexus_release ZIP mismatch!');

  const parsed = readZipEntries(zipReadNexus);
  assert.strictEqual(parsed.size, expectedEntries.length, `Expected ${expectedEntries.length} ZIP entries, got ${parsed.size}`);
  for (const exp of expectedEntries) {
    assert(parsed.has(exp.name), `ZIP missing entry: ${exp.name}`);
    const got = parsed.get(exp.name);
    assert.strictEqual(sha256(got), sha256(exp.data), `SHA-256 mismatch inside ZIP for ${exp.name}`);
    assert(!/\.(lib|log|exp|pdb)$/i.test(exp.name), `Forbidden artifact inside ZIP: ${exp.name}`);
    console.log(`[PASS] Verified ZIP entry: ${exp.name} (${got.length} B, sha256=${sha256(got).slice(0, 16)})`);
  }

  console.log(`[PASS] Written identical release ZIP (${zipBuf.length} B) to:`);
  console.log(`       - ${outDistZip}`);
  console.log(`       - ${outNexusZip}`);
  console.log(`[PASS] Written Nexus BBCode description (${fs.statSync(outBbcode).size} B): ${outBbcode}`);
  console.log('\nRELEASE PACKAGING & ROUND-TRIP VERIFICATION PASSED!');
}

main();

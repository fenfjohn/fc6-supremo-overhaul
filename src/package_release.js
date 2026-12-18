'use strict';

const fs = require('fs');
const path = require('path');
const zlib = require('zlib');
const crypto = require('crypto');
const assert = require('assert');

const { createZipBuffer } = require('E:/fc6/fc6_gear_perk_studio/compiler/build_mod');

const PROJECT_ROOT = 'E:/fc6/fc6_supremo_overhaul';
const DIST_DIR = path.join(PROJECT_ROOT, 'dist');
const NATIVE_DIR = path.join(DIST_DIR, 'native');
const NEXUS_RELEASE_DIR = 'E:/fc6/nexus_release';

const VERSION = '1.1';
const ROOT_FOLDER = `SupremoOverhaul_v${VERSION}`;
const ZIP_FILENAME = `SupremoOverhaul_v${VERSION}.zip`;
const BBCODE_FILENAME = 'mod7_supremo_overhaul_description.bbcode.txt';

const SRC_A3 = path.join(DIST_DIR, 'SupremoOverhaul_Base.a3');
const SRC_INSTALLER_A3 =
  'E:/fc6/fc6_gear_perk_studio/tools/FCModInstaller/FCModInstaller/ModifiedFilesFC6/SupremoOverhaul_Base.a3';
const SRC_VERSION_DLL = path.join(NATIVE_DIR, 'version.dll');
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
    '      version.dll                        <- Multi-plugin zero-dependency proxy loader',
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
    '  5. F11 Live INI Hot-Reload & Dual-Plugin version.dll:',
    '     Zero dependency on FC6 DLSS or ReShade; upgraded version.dll auto-loads BOTH',
    '     peek_jump_drop_aim.dll (Peek & The Jump-Drop Aim) and fc6_supremo_overhaul.dll.',
    '',
    'Installation (English):',
    '  1. IMPORTANT: If upgrading from EnhancedAirJumpAllSupremos.a3, UNCHECK it in',
    '     FC6ModInstaller.exe first.',
    '  2. Copy 1_Install_With_FC6ModInstaller\\SupremoOverhaul_Base.a3 into your',
    '     FC6ModInstaller ModifiedFilesFC6\\ folder, check it, and click Install.',
    '  3. (Optional / Full Experience) Copy all 3 files from',
    '     2_Optional_Copy_To_FarCry6_bin\\ (version.dll, fc6_supremo_overhaul.dll,',
    '     fc6_supremo_overhaul.ini) into <Far Cry 6>\\bin\\ (overwrite old version.dll if',
    '     you already use Peek & The Jump-Drop Aim — this upgraded loader runs both).',
    '  4. Launch Far Cry 6. Edit fc6_supremo_overhaul.ini anytime & press F11 to reload.',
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
    '  5. F11 实时热重载 & 升级版多插件 version.dll 代理：',
    '     不依赖 FC6 DLSS 或 ReShade，新版 version.dll 可同目录自动双加载',
    '     peek_jump_drop_aim.dll（自由探头与跳瞄）与 fc6_supremo_overhaul.dll。',
    '',
    '安装步骤（简体中文）：',
    '  1. 【重要】若此前安装过旧版 EnhancedAirJumpAllSupremos.a3，请先在',
    '     FCModInstaller 中取消勾选旧版。',
    '  2. 将 1_Install_With_FC6ModInstaller\\SupremoOverhaul_Base.a3 放入',
    '     FCModInstaller 的 ModifiedFilesFC6\\ 目录，勾选后点击 Install 安装。',
    '  3. （强烈建议安装完整功能）将 2_Optional_Copy_To_FarCry6_bin\\ 下的 3 个文件',
    '     （version.dll、fc6_supremo_overhaul.dll、fc6_supremo_overhaul.ini）复制到',
    '     游戏目录 <Far Cry 6>\\bin\\（与 FarCry6.exe 同级；若你已安装 Peek & Jump-Drop Aim，',
    '     直接覆盖旧版 version.dll 即可同时自动加载两个原生 Mod）。',
    '  4. 进游戏按 F11 可随时热重载 fc6_supremo_overhaul.ini 配置；运行日志记录于',
    '     同目录 fc6_supremo_overhaul.log。',
    '',
    '卸载方法 / Uninstallation：',
    '  - 在 FCModInstaller 中取消勾选 SupremoOverhaul_Base.a3 后点 Install；',
    '  - 若还需继续使用 Peek & Jump-Drop Aim，只删除 bin\\ 下的 fc6_supremo_overhaul.*',
    '    并保留 version.dll 即可；若全部卸载则连同 version.dll 一并删除。',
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
    '[b]Layer 2 — Optional Native DLL ([code]fc6_supremo_overhaul.dll[/code] + [code]version.dll[/code]):[/b]',
    '[list]',
    '[*][b]Médico 4-Pack Active Combo (Zero Truesight Filter):[/b] Fires Exterminador 5 homing rockets immediately at animation start ([b]t=0.00s[/b]) and switches cleanly after full burst completion ([b]1.00s[/b]) to the accelerated Fantasma 3-round poison salvo — completing everything [b]before the 2.733s back-to-1P camera & 3.233s animation end[/b]. At activation ([b]t=0.90s[/b]), grants 30s AreaHeal + composite buff, Gladiador +200 overheal, Volta EMP shock, Furioso firebomb blast, and a [b]3.0s[/b] self-damage immunity window.',
    '[*][b]Triador Enhanced Utility:[/b] Keeps 30s Truesight + wall-pierce + composite buff, and adds Gladiador +200 overheal + continuous 40 HP/s Medic AreaHeal & fire extinguish (without firing offensive salvos).',
    '[*][b]Refresh-Only Duration & Animation-Safe Manual Cancel:[/b] Re-triggering refreshes duration cleanly without stacking buffs. Automatically reads your custom Supremo key from [code]remappings.xml[/code]; press your Supremo key again (or [b]LB+RB[/b] on controller) to cancel early — protected automatically during full release animations and active salvo ([code]ProtectManualCancelDuringAnim = 1[/code]) so rapid double-taps never kill your buffs early.',
    '[*][b]Highest-Priority Self-Revive Override (Anti-Instant-Death Bypass):[/b] Prevents instant-death damage ([b]self-explosions/suicide, fatal falls, vehicle explosions, drowning/swimming, fire[/b], and hidden revive cooldowns) from bypassing the Médico/Triador Self-Revive window and causing unexpected death, while granting [b]3.0s[/b] downed DoT/follow-up invulnerability and auto fire extinguish. Strictly preserves scripted fatal QTEs & out-of-bounds DeathZones.',
    '[*][b]F11 Hot-Reload & Multi-Plugin Loader:[/b] Edit [code]fc6_supremo_overhaul.ini[/code] and press [b]F11[/b] live in-game. Ships with an upgraded zero-dependency [code]version.dll[/code] that automatically co-loads both [code]peek_jump_drop_aim.dll[/code] and [code]fc6_supremo_overhaul.dll[/code].',
    '[/list]',
    '',
    '[b]Installation:[/b]',
    '[list=1]',
    '[*][b]Upgrading from EnhancedAirJumpAllSupremos?[/b] Uncheck [code]EnhancedAirJumpAllSupremos.a3[/code] in [b]FC6ModInstaller.exe[/b] first.',
    '[*]Place [code]1_Install_With_FC6ModInstaller\\SupremoOverhaul_Base.a3[/code] into [code]ModifiedFilesFC6\\[/code], check it, and click [b]Install[/b].',
    '[*](Optional / Recommended) Copy all 3 files from [code]2_Optional_Copy_To_FarCry6_bin\\[/code] ([code]version.dll[/code], [code]fc6_supremo_overhaul.dll[/code], [code]fc6_supremo_overhaul.ini[/code]) to [code]<Far Cry 6>\\bin\\[/code]. Overwriting the older single-plugin [code]version.dll[/code] from [i]Peek & The Jump-Drop Aim[/i] is safe and loads both plugins together.',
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
    '[b]第二层 — 可选原生 C++ DLL 增强层（[code]fc6_supremo_overhaul.dll[/code] + [code]version.dll[/code]）：[/b]',
    '[list]',
    '[*][b]济世医四合一极限爆发（不触发三圣穿墙视野滤镜）：[/b]在济世医动画起手 [b]t=0.00s[/b] 瞬间即抢先装填发射「轰杀猩」5 发追踪火箭（等待完整 [b]1.00 秒[/b]防单槽切枪打断），紧接着衔接加速后的「毒幽灵」3 轮毒气齐射，在 [b]2.733s 切回第一人称及 3.233s 动作结束前全部射完[/b]；[b]t=0.90s[/b] 激活帧同步释放 30 秒治疗光环与综合 Buff、「角斗士」+200 过量治疗、「万伏雷」EMP 脉冲与「狱炎人」烈焰冲击波，并开启 [b]3.0 秒[/b]防自伤免疫窗口。',
    '[*][b]三圣使者辅助增强：[/b]保留 30 秒透视穿墙射击 + 综合 Buff，同时追加「角斗士」+200 过量治疗与持续 [b]40 HP/秒[/b]济世医治疗光环及灭火效果（不释放四合一攻击技）。',
    '[*][b]仅刷新时间 & 动画期防误触手动取消：[/b]技能激活期间再次触发仅重置计时而不叠加增益；自动读取 [code]remappings.xml[/code] 中的自定义背包按键，动画播完后再次按下技能键（或手柄 [b]LB+RB[/b]）可手动提前取消大招。默认开启 [code]ProtectManualCancelDuringAnim = 1[/code]，全破敌背包在释放动画及齐射期自动屏蔽手动取消，防止连按按键误消刚开的 Buff。',
    '[*][b]最高优先级重伤自拉保护（防即死伤害绕过济世医复活窗口导致意外死亡）：[/b]背包具备自拉被动且充能就绪时，[b]可以防止即死伤害绕过济世医（及三圣）复活窗口导致意外死亡[/b]（全面拦截[b]自爆、坠亡、车辆殉爆、淹溺[/b]、火焰与隐藏冷却跳过），保送进入自拉倒地并立即灭火+提供 [b]3.0 秒[/b]倒地抗补刀/抗 DoT 无敌；同时严格放行剧情 QTE 必死与越界死亡区。',
    '[*][b]F11 实时热重载 & 升级版多插件代理：[/b]可随时修改 [code]fc6_supremo_overhaul.ini[/code] 后游戏内按 [b]F11[/b] 热重载；附带零第三方依赖的新版 [code]version.dll[/code] 可同时自动加载 [code]peek_jump_drop_aim.dll[/code] 与 [code]fc6_supremo_overhaul.dll[/code]。',
    '[/list]',
    '',
    '[b]安装方法：[/b]',
    '[list=1]',
    '[*][b]从旧版升级请注意：[/b]请先在 [b]FC6ModInstaller.exe[/b] 中取消勾选旧版 [code]EnhancedAirJumpAllSupremos.a3[/code]。',
    '[*]将压缩包内 [code]1_Install_With_FC6ModInstaller\\SupremoOverhaul_Base.a3[/code] 放入管理器的 [code]ModifiedFilesFC6\\[/code] 目录，勾选后点击 [b]Install[/b] 安装。',
    '[*]（强烈建议安装完整功能）将 [code]2_Optional_Copy_To_FarCry6_bin\\[/code] 下的 3 个文件（[code]version.dll[/code]、[code]fc6_supremo_overhaul.dll[/code]、[code]fc6_supremo_overhaul.ini[/code]）复制到《孤岛惊魂 6》的 [code]bin\\[/code] 目录（与 [code]FarCry6.exe[/code] 同级；若你已装有 [i]Peek & The Jump-Drop Aim[/i]，直接覆盖旧版 [code]version.dll[/code] 即可同时运行两个模组）。',
    '[/list]',
  ].join('\r\n');
}

function main() {
  console.log(`=== Packaging ${ZIP_FILENAME} ===`);

  for (const p of [SRC_A3, SRC_INSTALLER_A3, SRC_VERSION_DLL, SRC_SUPREMO_DLL, SRC_SUPREMO_INI]) {
    assert(fs.existsSync(p), `Missing required build artifact: ${p}`);
  }

  const bufA3 = fs.readFileSync(SRC_A3);
  const bufInstA3 = fs.readFileSync(SRC_INSTALLER_A3);
  assert(bufA3.equals(bufInstA3), 'dist SupremoOverhaul_Base.a3 differs from ModifiedFilesFC6 mirror!');

  const bufVer = fs.readFileSync(SRC_VERSION_DLL);
  const bufDll = fs.readFileSync(SRC_SUPREMO_DLL);
  const bufIni = fs.readFileSync(SRC_SUPREMO_INI);
  const bufReadme = Buffer.from(buildReadmeTxt(), 'utf8');

  const expectedEntries = [
    { name: `${ROOT_FOLDER}/1_Install_With_FC6ModInstaller/SupremoOverhaul_Base.a3`, data: bufA3 },
    { name: `${ROOT_FOLDER}/2_Optional_Copy_To_FarCry6_bin/version.dll`, data: bufVer },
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

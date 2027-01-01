# Far Cry 6 — Supremo Overhaul (`fc6-supremo-overhaul`)

A comprehensive two-layer rework of *Far Cry 6* Supremo backpacks — combining a standalone `.a3` gameplay/UI package (`SupremoOverhaul_Base.a3`) with a zero-dependency native x64 C++ plugin (`fc6_supremo_overhaul.dll` + unified Steam/Ubisoft Connect `dinput8.dll` multi-plugin proxy loader).

👉 **Download ready-to-use packages from [Releases](../../releases)** (`SupremoOverhaul_v1.2.9.zip`).

---

## ✨ Features (v1.2.9)

### Layer 1 — `SupremoOverhaul_Base.a3` (Data & UI Patch)
- **Boosted Air Jump on All 16 Player Supremos**: `fMaxSpeed` `15 -> 32`, `fMaxAcceleration` `250 -> 600`, `fMaxHeight` `1.2 -> 2.5` (preserving crisp `0.30s` vanilla burst cadence). **Furioso** retains its vanilla flame burst (`9015339878144484`); all other 14 player Supremos gain clean No-Fire Air Jump (`Gadgets/Jetpack_NoFire`, `9015993000000001`).
- **30s Non-Stacking Composite Buff (`supremo_ultimate_buff`)** on **Médico**, **Triador**, and **Furioso**: merges Gladiador (`juggernaut`), Furioso (`firebombplan`), and Volta (`torreta`) bonus attributes into a single 30s buff, and grants passive Self-Revive (`flag_allowselfrevive`).
- **Downed & Self-Revive Safety**: zeroed downed/revive damage multiplier, `0s` self-revive cooldown, `6.0s` post-revive invulnerability, and `100m` water self-revive depth across all 7 `CountersService` and 5 `ReviveService` templates.
- **Cross-Category Supremo Transmog (All 29 Official Appearances)**: Freely swap the appearance of **Médico**, **Triador**, and **Furioso** to **any skin from any Supremo category/type** across all 29 official appearances (vanilla unlock progression preserved) + expanded Phoenix UI grid (`6 -> 99` rows).
- **Accelerated Fantasma Salvo**: compresses `PoisonStrike` cadence (`fBusyDuration` `0.666s -> 0.40s`, `fFireBurstTimespanOverride` `2.0s -> 1.20s`) so combos finish cleanly inside the `3.233s` animation.

### Layer 2 — Optional Native C++ Plugin (`fc6_supremo_overhaul.dll` + `dinput8.dll`)
- **Médico & Furioso 4-Pack Active Combo (Zero Truesight Filter)**:
  - Fires **Exterminador** 5 homing rockets immediately at animation start (`t=0.00s`), waits for the burst (`1.00s`), and chains cleanly into the accelerated **Fantasma** 3-round poison salvo before returning to 1P camera (`2.733s` / `3.233s`).
  - At activation (`t=0.90s`), triggers **Gladiador** +200 overheal, **Volta** blue EMP shockwave (with Root-bone VFX fallback), **Furioso** firebomb blast (kept native on Furioso with no double-firing and `2.0s` PostFx), and 30s `40 HP/s` AreaHeal + Composite Buff, shielded by a `3.0s` self-damage immunity window.
  - **Furioso** strictly preserves its boosted vanilla flame Air Jump (`9015339878144484`).
- **Triador Enhanced Utility & *La Varita* Magazine Preservation**:
  - Retains 30s Truesight + wall-piercing *La Varita* + Composite Buff, plus Gladiador +200 overheal and continuous `40 HP/s` Médico AreaHeal & fire extinguish (without firing offensive supers).
  - Hooks `CSuperAbilityHunterVision::Deactivate` (cold path, 0 FPS impact) so *La Varita* preserves its remaining Triador magazine rounds in Normal mode on auto-expire or manual cancel — even when reserve ammo is `0/0` (equipped or holstered, SP/Host/Client; `[Triador] PreserveLaVaritaAmmo = 1`).
- **Refresh-Only, Animation-Safe Manual Cancel & Downed Softlock Fix**:
  - Re-triggering while active refreshes duration cleanly without stacking.
  - Automatically reads your Supremo keybind from `remappings.xml` (or controller `LB+RB`) so pressing it again after the animation ends cancels the active Super cleanly (`ProtectManualCancelDuringAnim = 1`).
  - Prevents pressing the Supremo key right after entering Downed state from reviving to alive HP while staying stuck in `CStateDown` (respects knockdown tag `0x3B` and permissions `0x81`/`0x91`, clears persistent trigger `0x75` before fallback revives, guards `RequestRevive` against `CStateSuper` `0xF8`, adds a cold-path recovery watchdog, defers `MedicSalvo` equip while downed, and fixes synchronous SP/Host double `MedicCombo`).
- **Highest-Priority Self-Revive Override (Instant-Death Bypass Protection)**:
  - Prevents fatal/instant-death hits from bypassing Self-Revive and causing unexpected death (**self-explosions/suicide, fatal falls, vehicle explosions, fire, drowning/swimming**, and hidden cooldowns), while strictly preserving scripted fatal QTEs and map DeathZones — complete with `3.0s` downed invulnerability and instant fire extinguish.
- **Full Co-op Host + Client Sync & Steam 2023 Compatibility**:
  - Unified zero-dependency **`dinput8.dll`** proxy loader works on **both Steam and Ubisoft Connect** (replaces legacy `version.dll`, which Steam preloads from `System32`) and co-loads `peek_jump_drop_aim.dll` alongside `fc6_supremo_overhaul.dll`.
  - **15 hooks / 81 dual-verified symbols** across `bin` (`0x6824D119`) and `bin_plus` (`0x644BBD74`) with Denuvo-safe main code section selection (`VA=0x1000` / pure RX), guard-page-safe MBI chunk scanning, and Denuvo VM `0xE9` thunk tolerance.
  - Prioritizes `CLocalPlayerManager` for zero-lag local player filtering, replicates full combos & refresh via `OnNetReplicatedSuperState`, and automatically self-heals No-Fire Air Jump zombie-pocket deadlocks (`inv+0x1F8` missing while stuck in `pockets[20][0]`) via official `AddItemToMap (vt+0x168)`.
- **Zero-Syscall Fishing Rod Save & Co-op Auto-Repair (v1.2.9)**:
  - Hooks `CRpgGearGrid_ValidateGridDesc` (SaveLoad) and `CRpgInventoryItem_Unpack` (co-op sync/purchase) with a 0-syscall L1 fast-path filter (eliminating per-call `VirtualQuery` VAD lock contention).
  - Automatically repairs vanilla 3-slot, legacy Rifle-slot, and bad v1.4 Fishing Rod saves while preserving top-row slots `0..2` when paired with **[Expanded Weapon and Supremo Mod Slots v1.5](https://github.com/fenfjohn/Expanded-Weapon-and-Supremo-Mod-Slots-Dual-Effect-Weapon-Mods)** (`[General] AutoRepairFishingRodSlots = 1`, rate-limited logging, `[PerfAudit] fishGrid` telemetry).
- **Live INI Hot-Reload (`F11`)**: edit `fc6_supremo_overhaul.ini` and press `F11` in-game anytime.

---

## 🚀 Installation & Usage

### Prerequisites
- `FC6ModInstaller.exe` (for Layer 1 `.a3` installation)
- *Far Cry 6* (Steam or Ubisoft Connect / Ubisoft+)

### Step-by-Step Installation
1. Download `SupremoOverhaul_v1.2.9.zip` from [Releases](../../releases).
2. *(Upgrading from `EnhancedAirJumpAllSupremos.a3`?)* Uncheck the old `.a3` in `FC6ModInstaller.exe` first.
3. Place `1_Install_With_FC6ModInstaller\SupremoOverhaul_Base.a3` into `FC6ModInstaller\ModifiedFilesFC6\`, check it, and click **Install**.
   - **Steam users**: In the installer dialog, select `steamapps\common\Far Cry 6\bin\FarCry6.exe`, click **Install** only, close the installer, and launch the game **from Steam** (the installer's built-in launch button does not work on Steam).
4. *(Recommended for full features)* Copy all 3 files from `2_Optional_Copy_To_FarCry6_bin\` (`dinput8.dll`, `fc6_supremo_overhaul.dll`, `fc6_supremo_overhaul.ini`) into `<Far Cry 6>\bin\` alongside `FarCry6.exe` (or `bin_plus\` for Ubisoft+).
   - **Upgrading from v1.1 / older builds?** **Delete any old `version.dll`** from `<Far Cry 6>\bin\` to avoid duplicate proxy loaders.

### 10-Second Verification & Troubleshooting
After launching *Far Cry 6*, check `<Far Cry 6>\bin\` for:
- `fc6_mod_loader.log` — confirms `dinput8.dll` loaded `fc6_supremo_overhaul.dll` (and `peek_jump_drop_aim.dll` if installed).
- `fc6_supremo_overhaul.log` — confirms `v1.2.9` initialized (`DynamicAOB-CrossBuild`) and installed all 15 hooks.

### Co-op Sync Requirements
When playing co-op, **both Host and Client must install the exact same version** of `SupremoOverhaul_Base.a3`, `dinput8.dll`, `fc6_supremo_overhaul.dll`, and `fc6_supremo_overhaul.ini`.

### Key INI Options (`fc6_supremo_overhaul.ini`, hot-reload with `F11`)
| Section | Key | Default | Description |
| :--- | :--- | :---: | :--- |
| `[General]` | `HotReloadKey` | `0x7A` (`F11`) | Live reload key for INI changes |
| `[General]` | `EnableLog` | `1` | Write diagnostic log `fc6_supremo_overhaul.log` |
| `[General]` | `EnableManualCancelOnSecondPress` | `1` | Press Supremo key again to cancel active Super |
| `[General]` | `ProtectManualCancelDuringAnim` | `1` | Block manual cancel during release anim & salvo |
| `[General]` | `ManualCancelGamepadCombo` | `1` | Controller `LB+RB` manual cancel |
| `[General]` | `AutoRepairFishingRodSlots` | `1` | Auto-repair legacy / vanilla / v1.4 Fishing Rod saves |
| `[Medic]` | `EnableMedicCombo` | `1` | Enable 4-pack combo on Médico & Furioso |
| `[Medic]` | `EarlyLaunchOnAnimStart` | `1` | Launch rockets/poison immediately at `t=0.00s` |
| `[Medic]` | `SelfDamageImmunitySeconds` | `3.0` | Self-damage immunity window (seconds) |
| `[Triador]` | `EnableTriadorEnhancement` | `1` | +200 overheal & 30s AreaHeal on Triador |
| `[Triador]` | `PreserveLaVaritaAmmo` | `1` | Keep remaining *La Varita* clip rounds after Triador ends |
| `[SelfRevive]` | `EnablePriorityOverride` | `1` | Block instant-death bypasses during Self-Revive |
| `[SelfRevive]` | `DownedInvulSeconds` | `3.0` | Invulnerability window while downed |
| `[SelfRevive]` | `PostReviveInvulSeconds` | `6.0` | Invulnerability window after reviving |

### Uninstallation
- Uncheck `SupremoOverhaul_Base.a3` in `FC6ModInstaller.exe` and click **Install**.
- Remove `fc6_supremo_overhaul.dll`, `fc6_supremo_overhaul.ini`, and `fc6_supremo_overhaul.log` from `<Far Cry 6>\bin\`.
- Only remove `dinput8.dll` if you are not using `peek_jump_drop_aim.dll`.

---

## 🛠️ Repository Layout

- [`native/`](native/) — Standalone C++20 source:
  - `supremo_overhaul.cpp`, `config.h`, `hook_engine.h`, `symbol_resolver.h`, `fc6_signatures.h`
  - `dinput8_proxy.cpp`, `dinput8_proxy.def` (unified Steam + Ubisoft Connect multi-plugin loader)
  - `version_proxy.cpp`, `version_proxy.def` (legacy Ubisoft proxy retained for reference)
  - `test_unit.cpp`, `test_dinput8_proxy.cpp`, `test_version_proxy.cpp`
- [`src/`](src/) — Build, signature generation, verification, and packaging scripts:
  - `build_native.ps1` (uses `zig` from `PATH` or `$env:ZIG_EXE`), `gen_signatures.py` (`FC6_GAME_DIR`), `verify_native_binary.js`
  - `build_supremo_overhaul_a3.js`, `verify_supremo_overhaul_a3.js`, `package_release.js` (`FC6_TAKEDOWN_DIR`, `FC6_STUDIO_DIR`, `FC6_INSTALLER_DIR`, `FC6_NEXUS_DIR`, `FC6_FCB_CONVERTER`)
- [`dist/`](dist/) — Default `fc6_supremo_overhaul.ini` and Layer 1 manifest (`supremo_overhaul_base_manifest.json`)

---

## 📋 Changelog Summary

- **v1.2.9**: Fixed v1.2.8 Fishing Rod hook dead code & `VirtualQuery` VAD lock contention; switched to 0-syscall L1 fast-path hooks on `CRpgGearGrid_ValidateGridDesc` + `CRpgInventoryItem_Unpack` (15 hooks / 81 dual-verified symbols) with rate-limited logs and `[PerfAudit] fishGrid` telemetry.
- **v1.2.8**: Initial prototype for automatic Fishing Rod save slot repair (superseded by v1.2.9).
- **v1.2.7**: Added `CSuperAbilityHunterVision::Deactivate` hook to preserve *La Varita* remaining clip rounds after Triador ends (`PreserveLaVaritaAmmo = 1`).
- **v1.2.6**: Fixed downed-state softlock when pressing Supremo immediately after getting downed + post-revive watchdog + fixed synchronous SP/Host double `MedicCombo`.
- **v1.2.5**: Granted Furioso full Médico parity (Layer 1 & Layer 2) while preserving boosted vanilla flame Air Jump (`9015339878144484`).
- **v1.2.4**: Fixed zombie-pocket deadlock (`pockets[20][0]` vs `inv+0x1F8`) for No-Fire Air Jump across all non-Furioso Supremos.
- **v1.2.3**: Fixed Steam 2023 (`0x644BBD74`) 60s AOB timeout via Denuvo-safe section selection (`VA=0x1000` / pure RX), MBI chunk scanning, and VM `0xE9` thunk tolerance; full co-op host/client adaptation + unified `dinput8.dll`.
- **v1.1**: Cross-category Supremo Transmog (29 skins), instant-death Self-Revive bypass protection, full Medic 4-pack salvo, blue EMP VFX, auto-detected `remappings.xml` cancel keybind.

---

## 中文说明

**《孤岛惊魂 6》破敌背包综合强化（Supremo Overhaul v1.2.9）** 采用「独立基础 `.a3` 补丁包 + 零依赖原生 C++ 插件」双层架构：

### 核心功能
- **第一层（`SupremoOverhaul_Base.a3`）**：
  - 全 16 个玩家背包强化空中跳跃（速度 `15 → 32`、加速度 `250 → 600`、高度 `1.2 → 2.5`、保持 `0.30s` 推进节奏）；**狱炎人**保留带火喷气推进，其余 14 个背包升级为无火焰空跳。
  - **济世医、三圣使者、狱炎人**均获得 30 秒不可叠加综合增益（`supremo_ultimate_buff`）、被动重伤自拉（`flag_allowselfrevive`）以及全部 29 套官方破敌背包皮肤跨类别自由幻化（+ 99 行界面解锁）。
  - 全部 7 组 `CountersService` 与 5 组 `ReviveService` 模板安全强化（0 秒自拉冷却、倒地免伤、起身后 6 秒无敌、100 米深水可自拉）；压缩毒幽灵齐射周期（`0.40s` / `1.20s`）。
- **第二层（`fc6_supremo_overhaul.dll` + 通用多插件 `dinput8.dll`）**：
  - **济世医 & 狱炎人四合一连携**：`t=0.00s` 起手发射轰杀猩 5 发追踪火箭 -> 毒幽灵 3 轮毒气齐射；`t=0.90s` 同步触发角斗士 +200 过量治疗、万伏雷蓝色 EMP、狱炎人烈焰冲击波（狱炎人保留原版不双发及 `2.0s` PostFx）、30 秒 `40 HP/秒` 治疗灭火光环与 `3.0s` 防自伤免疫；狱炎人完整保留加强版带火喷气推进。
  - **三圣使者强化与魔法棒弹药保留**：保留 30 秒透视穿墙射击 + 综合 Buff，附加 +200 过量治疗与持续治疗灭火光环；技能自然到期或手动取消后，**即使备弹为 0（0/0）也会保留魔法棒（La Varita）弹匣内剩余弹药**（`[Triador] PreserveLaVaritaAmmo = 1`）。
  - **仅刷新时间、防误触手动取消与倒地软锁修复**：自动读取 `remappings.xml` 按键（或手柄 `LB+RB`），释放动画与齐射期间防误触；根治刚倒地立刻按背包键导致的卡 `CStateDown` 无法移动软锁（v1.2.6）。
  - **最高优先级自拉保护**：拦截**自爆、坠亡、车辆殉爆、淹溺、火焰**与隐藏冷却跳过，提供 `3.0s` 倒地无敌与自动灭火（保留剧情 QTE 与越界死亡区）。
  - **Steam + Ubisoft Connect 双平台通用 & 联机双端适配**：统一 `dinput8.dll` 代理取代旧版 `version.dll`，同目录自动双加载 `peek_jump_drop_aim.dll` 与 `fc6_supremo_overhaul.dll`；**15 个 Hook / 81 个双版本签名**（兼容 `bin` 与 Steam 2023 `bin_plus`，修复 Denuvo 节名/跳转与 60s 超时）；自动自愈非狱炎人背包僵尸口袋项无火推进器死锁；`CLocalPlayerManager` 精准本地过滤。
  - **零系统调用钓竿旧存档/联机同步修复（v1.2.9）**：改挂 `CRpgGearGrid_ValidateGridDesc` 与 `CRpgInventoryItem_Unpack`，消除 `VirtualQuery` VAD 树锁竞争，搭配 [Expanded Weapon and Supremo Mod Slots v1.5](https://github.com/fenfjohn/Expanded-Weapon-and-Supremo-Mod-Slots-Dual-Effect-Weapon-Mods) 可自动修复原版 3 槽、旧步枪槽位及 v1.4 异常钓竿存档（保留上排 `0..2` 配件槽；`[General] AutoRepairFishingRodSlots = 1`；支持 `[PerfAudit] fishGrid` 联机计数）。
  - **F11 实时热重载**：随时修改保存 `fc6_supremo_overhaul.ini` 后游戏内按 `F11` 即刻生效。

### 安装步骤
1. 从 [Releases](../../releases) 下载 `SupremoOverhaul_v1.2.9.zip`。
2. 若曾安装旧版 `EnhancedAirJumpAllSupremos.a3`，请先在 `FC6ModInstaller.exe` 中取消勾选旧版。
3. 将 `1_Install_With_FC6ModInstaller\SupremoOverhaul_Base.a3` 放入 `FC6ModInstaller\ModifiedFilesFC6\`，勾选后点击 **Install**。
   - **Steam 版提示**：弹窗请选择 `steamapps\common\Far Cry 6\bin\FarCry6.exe`，点击左下角「W 安装模组」后关闭管理器，直接从 **Steam** 启动游戏即可（管理器自带启动按钮对 Steam 版无效）。
4. （推荐完整体验）将 `2_Optional_Copy_To_FarCry6_bin\` 下的 `dinput8.dll`、`fc6_supremo_overhaul.dll`、`fc6_supremo_overhaul.ini` 复制到 `<Far Cry 6>\bin\`（Ubisoft+ 为 `bin_plus\`），并**删除旧版 `version.dll`**。
5. **排障与联机**：启动后检查 `bin\` 下的 `fc6_mod_loader.log` 与 `fc6_supremo_overhaul.log`（确认 `v1.2.9` 激活全部 15 个 Hook）。联机时**房主与客机必须安装完全相同的上述文件**。

### 卸载方法
- 在 `FC6ModInstaller.exe` 取消勾选 `SupremoOverhaul_Base.a3` 并点击 Install；
- 删除 `<Far Cry 6>\bin\` 下的 `fc6_supremo_overhaul.*`（如未安装 `peek_jump_drop_aim.dll`，可一并删除 `dinput8.dll`）。

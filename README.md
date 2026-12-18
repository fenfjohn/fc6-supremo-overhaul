# Far Cry 6 — Supremo Overhaul (`fc6-supremo-overhaul`)

A comprehensive two-layer rework of *Far Cry 6* Supremo backpacks — combining a standalone `.a3` gameplay/UI package (`SupremoOverhaul_Base.a3`) with a zero-dependency native x64 C++ plugin (`fc6_supremo_overhaul.dll` + multi-plugin `version.dll` proxy loader).

👉 **Download ready-to-use packages from [Releases](../../releases)** (`SupremoOverhaul_v1.1.zip`).

---

## ✨ Features

### Layer 1 — `SupremoOverhaul_Base.a3` (Data & UI Patch)
- **Boosted No-Fire Air Jump on All 16 Player Supremos**: `fMaxSpeed` `15 -> 32`, `fMaxAcceleration` `250 -> 600`, `fMaxHeight` `1.2 -> 2.5` (preserving crisp `0.30s` vanilla burst cadence). *Furioso* retains its flame trail; all other 14 player Supremos gain clean No-Fire Air Jump (`Gadgets/Jetpack_NoFire`).
- **30s Non-Stacking Composite Buff (`supremo_ultimate_buff`)** on **Médico** & **Triador**: merges Gladiador (`juggernaut`), Furioso (`firebombplan`), and Volta (`torreta`) bonus attributes, and grants Triador passive Self-Revive (`flag_allowselfrevive`).
- **Downed & Self-Revive Safety**: zeroed downed/revive damage multiplier, `0s` self-revive cooldown, `6.0s` post-revive invulnerability, and `100m` water self-revive depth across all 7 `CountersService` and 5 `ReviveService` templates.
- **Cross-Category Supremo Transmog (All 29 Official Appearances)**: Freely swap the appearance of **Médico** and **Triador** to **any skin from any Supremo category/type** across all 29 official appearances (vanilla unlock progression preserved) + expanded Phoenix UI grid (`6 -> 99` rows).
- **Accelerated Fantasma Salvo**: compresses `PoisonStrike` cadence (`fBusyDuration` `0.666s -> 0.40s`, `fFireBurstTimespanOverride` `2.0s -> 1.20s`) so combos finish cleanly inside Médico's `3.233s` animation.

### Layer 2 — Optional Native C++ Plugin (`fc6_supremo_overhaul.dll` + `version.dll`)
- **Médico 4-Pack Active Combo (Zero Truesight Filter)**:
  - Fires **Exterminador** homing rockets immediately at animation start (`t=0.00s`), drains/drives the async projectile pool & mortar burst to completion, and chains smoothly into **Fantasma** poison canisters before returning to 1P camera.
  - At activation (`t=0.90s`), triggers **Gladiador** +200 overheal, **Volta** blue EMP shockwave (with Root-bone VFX fallback for Médico meshes), **Furioso** firebomb ring, and 30s AreaHeal + Composite Buff, shielded by a `3.0s` self-damage immunity window.
- **Triador Enhanced Utility**: retains 30s Truesight + wall-piercing *La Varita* + Composite Buff, plus Gladiador +200 overheal and continuous `40 HP/s` Médico AreaHeal & fire extinguish (without firing offensive supers).
- **Refresh-Only & Safe Manual Cancel**:
  - Re-triggering while active refreshes duration cleanly without stacking.
  - Automatically reads your Supremo keybind from `remappings.xml` (or controller `LB+RB`) so pressing it again after the animation ends cancels the active Super cleanly (`ProtectManualCancelDuringAnim = 1`).
  - Safe async callback lifecycle cleanup prevents freezes on menus or fast travel.
- **Highest-Priority Self-Revive Override (Instant-Death Bypass Protection)**: Prevents fatal/instant-death hits from bypassing Médico's/Triador's Self-Revive window and causing unexpected death (covering **self-explosions/suicide, fatal falls, vehicle explosions, fire, drowning/swimming**, and hidden cooldowns), while strictly preserving scripted fatal QTEs and map DeathZones — complete with `3.0s` downed invulnerability and instant fire extinguish.
- **Live INI Hot-Reload (`F11`) & Multi-Plugin `version.dll`**: zero dependency on DLSS or ReShade; co-loads both `peek_jump_drop_aim.dll` and `fc6_supremo_overhaul.dll`.

---

## 🚀 Installation

1. Download `SupremoOverhaul_v1.1.zip` from [Releases](../../releases).
2. *(Upgrading from `EnhancedAirJumpAllSupremos.a3`?)* Uncheck the old `.a3` in `FC6ModInstaller.exe` first.
3. Place `1_Install_With_FC6ModInstaller\SupremoOverhaul_Base.a3` into `FC6ModInstaller\ModifiedFilesFC6\`, check it, and click **Install**.
4. *(Recommended for full combo/cancel/revive features)* Copy all 3 files from `2_Optional_Copy_To_FarCry6_bin\` (`version.dll`, `fc6_supremo_overhaul.dll`, `fc6_supremo_overhaul.ini`) into `<Far Cry 6>\bin\` alongside `FarCry6.exe`.

---

## 🛠️ Repository Layout

- [`native/`](native/) — Standalone C++20 source (`supremo_overhaul.cpp`, `config.h`, `hook_engine.h`, `version_proxy.cpp`, `version_proxy.def`) and unit/proxy tests (`test_unit.cpp`, `test_version_proxy.cpp`)
- [`src/`](src/) — `.a3` builder/verifier (`build_supremo_overhaul_a3.js`, `verify_supremo_overhaul_a3.js`), native build & PE/signature verification (`build_native.ps1`, `verify_native_binary.js`), and release packager (`package_release.js`)
- [`dist/`](dist/) — Default `fc6_supremo_overhaul.ini` and Layer 1 manifest (`supremo_overhaul_base_manifest.json`)

---

## 中文简介

**《孤岛惊魂 6》破敌背包综合强化（Supremo Overhaul）** 采用「`.a3` 基础数据界面补丁 + 零依赖原生 C++ 插件」双层架构：

- **第一层（`SupremoOverhaul_Base.a3`）**：全 16 个玩家背包强化无火空中跳跃（仅狱炎人保留火焰）；济世医与三圣使者获得 30 秒不可叠加综合增益；全模板倒地与自拉安全调优（0 冷却、起身后 6 秒无敌、100 米深水可自拉）；**可以随意替换三圣背包和济世医背包的皮肤为任意类别背包的任意皮肤**（全 29 套官方破敌背包外观跨类别整合 + 99 行菜单解锁）；毒幽灵齐射周期加速。
- **第二层（`fc6_supremo_overhaul.dll` + 升级版多插件 `version.dll`）**：
  - **济世医四合一连携**：起手瞬间装填并驱动异步弹体池依次发射「轰杀猩 5 发追踪火箭 -> 毒幽灵 3 轮毒气」，同步释放「万伏雷蓝色 EMP 冲击波 + 狱炎人烈焰光环 + 角斗士 +200 过量治疗 + 30 秒治疗灭火光环」，全程无三圣滤镜、自带 3 秒防自伤窗口。
  - **三圣使者强化**：保留穿墙透视与穿墙射击 + 综合 Buff，附加 +200 过量治疗与 30 秒持续治疗灭火光环（不放四合一攻击技）。
  - **仅刷新时间 & 安全手动取消**：自动读取 `remappings.xml` 中的自定义背包键（或手柄 `LB+RB`），动画与齐射期防误触保护，结束后再按即可随时中止大招并进入冷却。
  - **最高优先级自拉保护（防即死伤害绕过复活窗口） & F11 实时热重载**：**可以防止即死伤害绕过济世医（及三圣）复活窗口导致意外死亡**（全面拦截**自爆、坠亡、车辆殉爆、淹溺**、火焰与隐藏冷却跳过，强行保送进入自拉倒地并提供 3 秒倒地无敌与自动灭火，同时保留剧情 QTE 与越界死亡区）；支持 `F11` 实时重载 INI 配置，且新版 `version.dll` 可同时自动双加载 `peek_jump_drop_aim.dll`。

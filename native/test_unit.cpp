#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <cassert>
#include <cstring>
#include <string>

#include "config.h"
#include "hook_engine.h"
#include "symbol_resolver.h"

namespace {

int g_failures = 0;

void Check(bool cond, const char* expr, int line) {
    if (!cond) {
        std::fprintf(stderr, "[FAIL] Line %d: %s\n", line, expr);
        ++g_failures;
    }
}

#define CHECK(expr) Check((expr), #expr, __LINE__)

void TestIniLoadingAndClamping() {
    wchar_t tmpDir[MAX_PATH]{};
    GetTempPathW(MAX_PATH, tmpDir);
    std::wstring iniPath = std::wstring(tmpDir) + L"fc6_supremo_test.ini";

    const char* rawIni =
        "[General]\r\n"
        "HotReloadKey = 0x7B\r\n"
        "EnableLog = 0\r\n"
        "EnableManualCancelOnSecondPress = 1\r\n"
        "ProtectManualCancelDuringAnim = 0\r\n"
        "ManualCancelDebounceSeconds = 0.02\r\n"
        "ManualCancelKeyOverride = 0x58\r\n"
        "ManualCancelGamepadCombo = 0\r\n"
        "AutoRepairFishingRodSlots = 0\r\n"
        "[Medic]\r\n"
        "EnableMedicCombo = 1\r\n"
        "EarlyLaunchOnAnimStart = 0\r\n"
        "ExterminadorBurstSeconds = 0.05\r\n"
        "FireExterminadorRockets = 0\r\n"
        "SelfDamageImmunitySeconds = 99.0\r\n"
        "[Triador]\r\n"
        "EnableTriadorEnhancement = 1\r\n"
        "GrantGladiadorOverheal = 1\r\n"
        "ContinuousAreaHeal = 0\r\n"
        "PreserveLaVaritaAmmo = 0\r\n"
        "[SelfRevive]\r\n"
        "EnablePriorityOverride = 1\r\n"
        "DownedInvulSeconds = -5.0\r\n"
        "PostReviveInvulSeconds = 8.5\r\n";

    FILE* f = _wfopen(iniPath.c_str(), L"wb");
    assert(f != nullptr);
    std::fwrite(rawIni, 1, std::strlen(rawIni), f);
    std::fclose(f);

    const supremo::ModConfig cfg = supremo::LoadConfigFromIni(iniPath);
    DeleteFileW(iniPath.c_str());

    CHECK(cfg.hotReloadKey == 0x7B);
    CHECK(cfg.enableLog == false);
    CHECK(cfg.protectManualCancelDuringAnim == false);
    CHECK(cfg.manualCancelDebounceSeconds >= 0.099f && cfg.manualCancelDebounceSeconds <= 0.101f); // clamped min 0.10
    CHECK(cfg.manualCancelKeyOverride == 0x58);
    CHECK(cfg.manualCancelGamepadCombo == false);
    CHECK(cfg.autoRepairFishingRodSlots == false);
    CHECK(cfg.medicEarlyLaunchOnAnimStart == false);
    CHECK(cfg.medicExterminadorBurstSeconds >= 0.249f && cfg.medicExterminadorBurstSeconds <= 0.251f); // clamped min 0.25
    CHECK(cfg.medicFireExterminadorRockets == false);
    CHECK(cfg.selfDamageImmunitySeconds >= 9.99f && cfg.selfDamageImmunitySeconds <= 10.01f); // clamped max 10.0
    CHECK(cfg.triadorContinuousAreaHeal == false);
    CHECK(cfg.triadorPreserveLaVaritaAmmo == false);
    CHECK(cfg.downedInvulSeconds >= -0.001f && cfg.downedInvulSeconds <= 0.001f); // clamped min 0.0
    CHECK(cfg.postReviveInvulSeconds >= 8.49f && cfg.postReviveInvulSeconds <= 8.51f);
}

void TestSelfRevivePriorityMatrix() {
    supremo::ModConfig cfg{}; // all defaults = true

    const uint32_t kFall2 = 0x98D0B756U;
    const uint32_t kFire1 = 0xB066A9DBU;
    const uint32_t kFire2 = 0x856BFEE5U;
    const uint32_t kDrown = 0x23984EF0U;

    // 1. QTE and DeathZone MUST ALWAYS STAY FATAL even when self-revive is ready!
    CHECK(supremo::ClassifyFatalContext(supremo::kHashQte, 0, false, false, false, false, kFall2, kFire1, kFire2, kDrown) == supremo::ReviveStimCause::QTE);
    CHECK(!supremo::ShouldOverrideReviveForSelfRevive(cfg, true, true, true, false, supremo::ReviveStimCause::QTE));

    CHECK(supremo::ClassifyFatalContext(supremo::kHashDeathZone, 0, false, false, false, false, kFall2, kFire1, kFire2, kDrown) == supremo::ReviveStimCause::DeathZone);
    CHECK(!supremo::ShouldOverrideReviveForSelfRevive(cfg, true, true, true, false, supremo::ReviveStimCause::DeathZone));

    // 2. Super not ready OR no self-revive flag OR already dead -> MUST NOT override!
    CHECK(!supremo::ShouldOverrideReviveForSelfRevive(cfg, false, true, true, false, supremo::ReviveStimCause::Fall));
    CHECK(!supremo::ShouldOverrideReviveForSelfRevive(cfg, true, false, true, false, supremo::ReviveStimCause::Fall));
    CHECK(!supremo::ShouldOverrideReviveForSelfRevive(cfg, true, true, false, false, supremo::ReviveStimCause::Fall));
    CHECK(!supremo::ShouldOverrideReviveForSelfRevive(cfg, true, true, true, true, supremo::ReviveStimCause::Fall));

    // 3. Fall, Fire, Suicide, Vehicle, Swimming, Drown, Cooldown -> MUST override when flag + super ready!
    CHECK(supremo::ClassifyFatalContext(supremo::kHashFall1, 0, false, false, false, false, kFall2, kFire1, kFire2, kDrown) == supremo::ReviveStimCause::Fall);
    CHECK(supremo::ShouldOverrideReviveForSelfRevive(cfg, true, true, true, false, supremo::ReviveStimCause::Fall));

    CHECK(supremo::ClassifyFatalContext(kFire1, 0, false, false, false, false, kFall2, kFire1, kFire2, kDrown) == supremo::ReviveStimCause::Fire);
    CHECK(supremo::ShouldOverrideReviveForSelfRevive(cfg, true, true, true, false, supremo::ReviveStimCause::Fire));

    CHECK(supremo::ClassifyFatalContext(0, 1, false, false, false, false, kFall2, kFire1, kFire2, kDrown) == supremo::ReviveStimCause::Suicide);
    CHECK(supremo::ShouldOverrideReviveForSelfRevive(cfg, true, true, true, false, supremo::ReviveStimCause::Suicide));

    CHECK(supremo::ClassifyFatalContext(0, 0, true, false, false, false, kFall2, kFire1, kFire2, kDrown) == supremo::ReviveStimCause::Vehicle);
    CHECK(supremo::ShouldOverrideReviveForSelfRevive(cfg, true, true, true, false, supremo::ReviveStimCause::Vehicle));

    CHECK(supremo::ClassifyFatalContext(kDrown, 0, false, true, false, false, kFall2, kFire1, kFire2, kDrown) == supremo::ReviveStimCause::Swimming);
    CHECK(supremo::ShouldOverrideReviveForSelfRevive(cfg, true, true, true, false, supremo::ReviveStimCause::Swimming));
    CHECK(supremo::ShouldOverrideReviveForSelfRevive(cfg, true, true, true, false, supremo::ReviveStimCause::Drown));
    CHECK(supremo::ShouldOverrideReviveForSelfRevive(cfg, true, true, true, false, supremo::ReviveStimCause::Cooldown));

    // 4. Per-flag INI disable honored
    cfg.overrideFall = false;
    CHECK(!supremo::ShouldOverrideReviveForSelfRevive(cfg, true, true, true, false, supremo::ReviveStimCause::Fall));
    CHECK(supremo::ShouldOverrideReviveForSelfRevive(cfg, true, true, true, false, supremo::ReviveStimCause::Suicide));
}

void TestManualCancelAndSalvoStateMachine() {
    supremo::ModConfig cfg{};
    cfg.manualCancelDebounceSeconds = 0.40f;

    // Inactive -> never cancel
    CHECK(!supremo::ShouldTriggerManualCancel(cfg, false, 1.0, true, false, false, false));
    // Within debounce -> never cancel even on rising edge
    CHECK(!supremo::ShouldTriggerManualCancel(cfg, true, 0.20, true, false, false, false));
    // Held key (not rising edge) -> never cancel
    CHECK(!supremo::ShouldTriggerManualCancel(cfg, true, 0.60, true, true, false, false));
    // Rising edge after debounce -> cancel!
    CHECK(supremo::ShouldTriggerManualCancel(cfg, true, 0.45, true, false, false, false));
    // Gamepad LB+RB rising edge after debounce -> cancel!
    CHECK(supremo::ShouldTriggerManualCancel(cfg, true, 0.50, false, false, true, false));

    // Animation & salvo protection checks
    CHECK(supremo::GetSuperAnimProtectionSeconds(supremo::kBpMedic, false) >= 3.29);
    CHECK(supremo::GetSuperAnimProtectionSeconds(supremo::kBpTriada, false) >= 3.89);
    CHECK(supremo::GetSuperAnimProtectionSeconds(supremo::kBpMedic, true) >= 4.84);
    CHECK(!supremo::ShouldTriggerManualCancel(cfg, true, 2.00, true, false, false, false, true));
    CHECK(!supremo::ShouldTriggerManualCancel(cfg, true, 2.00, false, false, true, false, true));
    CHECK(supremo::ShouldTriggerManualCancel(cfg, true, 2.00, true, false, false, false, false));
    cfg.protectManualCancelDuringAnim = false;
    CHECK(supremo::ShouldTriggerManualCancel(cfg, true, 2.00, true, false, false, false, true));

    // Salvo state machine: Exterminador + Fantasma
    supremo::MedicSalvoState st{};
    st.stage = supremo::MedicSalvoStage::EquipExterminador;
    st.fireExterminador = true;
    st.fireFantasma = true;
    st.stageEnterSec = 10.0;

    CHECK(supremo::AdvanceMedicSalvo(st, 10.00, false) == supremo::SalvoAction::CallAddAndEquipExterminador);
    CHECK(st.stage == supremo::MedicSalvoStage::WaitExterminadorWeapon);
    CHECK(supremo::AdvanceMedicSalvo(st, 10.05, false) == supremo::SalvoAction::None);
    CHECK(supremo::AdvanceMedicSalvo(st, 10.10, true) == supremo::SalvoAction::FireArtilleryNow);
    CHECK(st.stage == supremo::MedicSalvoStage::DelayBeforeFantasma);
    CHECK(supremo::AdvanceMedicSalvo(st, 10.40, false) == supremo::SalvoAction::None);
    CHECK(supremo::AdvanceMedicSalvo(st, 10.90, false) == supremo::SalvoAction::None);
    CHECK(supremo::AdvanceMedicSalvo(st, 11.10, false) == supremo::SalvoAction::CallAddAndEquipFantasma);
    CHECK(st.stage == supremo::MedicSalvoStage::WaitFantasmaWeapon);
    CHECK(supremo::AdvanceMedicSalvo(st, 11.15, true) == supremo::SalvoAction::FireArtilleryNow);
    CHECK(st.stage == supremo::MedicSalvoStage::Idle);
}

void TestRemappingsKeybindParser() {
    CHECK(supremo::ParseFc6KeyNameToVk("KB_F5") == VK_F5);
    CHECK(supremo::ParseFc6KeyNameToVk("KB_Z") == 'Z');
    CHECK(supremo::ParseFc6KeyNameToVk("CONTROL_MOUSE_BUTTON_4") == VK_XBUTTON1);
    CHECK(supremo::ParseFc6KeyNameToVk("CONTROL_MIDDLE_MOUSE_BUTTON") == VK_MBUTTON);
    CHECK(supremo::ParseFc6KeyNameToVk("KB_LALT") == VK_LMENU);
    CHECK(supremo::ParseFc6KeyNameToVk("") == 0);

    wchar_t tmpDir[MAX_PATH]{};
    GetTempPathW(MAX_PATH, tmpDir);
    std::wstring xmlPath = std::wstring(tmpDir) + L"fc6_remappings_test.xml";
    const char* rawXml =
        "<RemappingConfig>\r\n"
        "\t<remap name=\"REMAPPABLE_CONTROL_PLAYER_SUPER\" kbm=\"KB_F5\" />\r\n"
        "</RemappingConfig>\r\n";
    FILE* f = _wfopen(xmlPath.c_str(), L"wb");
    assert(f != nullptr);
    std::fwrite(rawXml, 1, std::strlen(rawXml), f);
    std::fclose(f);
    CHECK(supremo::LoadSupremoVkFromRemappingsXml(xmlPath) == VK_F5);
    DeleteFileW(xmlPath.c_str());
}

void TestDeepWaterSelfReviveDecisions() {
    supremo::ModConfig cfg{}; // defaults enabled

    // 1. ShouldSuppressDeepWaterReviveKill
    CHECK(supremo::ShouldSuppressDeepWaterReviveKill(cfg, true, true, false, false));
    // Charge already consumed mid-revive (superActive or inProgress keeps player alive!)
    CHECK(supremo::ShouldSuppressDeepWaterReviveKill(cfg, true, false, true, false));
    CHECK(supremo::ShouldSuppressDeepWaterReviveKill(cfg, true, false, false, true));
    // Missing self-revive flag or not ready/active/in-progress -> do NOT suppress
    CHECK(!supremo::ShouldSuppressDeepWaterReviveKill(cfg, false, true, true, true));
    CHECK(!supremo::ShouldSuppressDeepWaterReviveKill(cfg, true, false, false, false));
    // Config disables honored
    supremo::ModConfig noWater = cfg;
    noWater.overrideDrownAndSwim = false;
    CHECK(!supremo::ShouldSuppressDeepWaterReviveKill(noWater, true, true, false, false));
    supremo::ModConfig noPrio = cfg;
    noPrio.enablePriorityOverride = false;
    CHECK(!supremo::ShouldSuppressDeepWaterReviveKill(noPrio, true, true, true, true));

    // 2. ShouldOverrideCanTriggerSuperWhenDowned
    CHECK(supremo::ShouldOverrideCanTriggerSuperWhenDowned(cfg, true, true, true));
    CHECK(!supremo::ShouldOverrideCanTriggerSuperWhenDowned(cfg, false, true, true));
    CHECK(!supremo::ShouldOverrideCanTriggerSuperWhenDowned(cfg, true, false, true));
    CHECK(!supremo::ShouldOverrideCanTriggerSuperWhenDowned(cfg, true, true, false));
    CHECK(!supremo::ShouldOverrideCanTriggerSuperWhenDowned(noPrio, true, true, true));

    // 3. EvaluateWaterSelfReviveFallback
    // Not downed / already active / no key press / uncharged -> None
    CHECK(supremo::EvaluateWaterSelfReviveFallback(false, false, true, true, 10.0, 0.0, 12.0) == supremo::WaterReviveFallbackAction::None);
    CHECK(supremo::EvaluateWaterSelfReviveFallback(true, true, true, true, 10.0, 0.0, 12.0) == supremo::WaterReviveFallbackAction::None);
    CHECK(supremo::EvaluateWaterSelfReviveFallback(true, false, true, true, 0.0, 0.0, 12.0) == supremo::WaterReviveFallbackAction::None);
    CHECK(supremo::EvaluateWaterSelfReviveFallback(true, false, true, false, 10.0, 0.0, 12.0) == supremo::WaterReviveFallbackAction::None);
    // Anim never started: wait 0.30s, then trigger
    CHECK(supremo::EvaluateWaterSelfReviveFallback(true, false, true, true, 10.0, 0.0, 10.20) == supremo::WaterReviveFallbackAction::None);
    CHECK(supremo::EvaluateWaterSelfReviveFallback(true, false, true, true, 10.0, 0.0, 10.30) == supremo::WaterReviveFallbackAction::TriggerStartSuperDirect);
    // Anim started after key press (10.10 >= 10.00): wait 1.80s from anim start
    CHECK(supremo::EvaluateWaterSelfReviveFallback(true, false, true, true, 10.0, 10.10, 10.60) == supremo::WaterReviveFallbackAction::None);
    CHECK(supremo::EvaluateWaterSelfReviveFallback(true, false, true, true, 10.0, 10.10, 11.60) == supremo::WaterReviveFallbackAction::None);
    CHECK(supremo::EvaluateWaterSelfReviveFallback(true, false, true, true, 10.0, 10.10, 11.90) == supremo::WaterReviveFallbackAction::TriggerStartSuperDirect);

    // 4. ShouldBlockSetIsDeadWhenDowned (0x177c90d swimming kill -> SetIsDead @ 0x1760c20)
    // Alive (0), Dead (2), and Critical (3 = still alive grace buffer) MUST NEVER be blocked regardless of flags/windows
    CHECK(!supremo::ShouldBlockSetIsDeadWhenDowned(cfg, 0, true,  0, false, true, true, true, true, true));
    CHECK(!supremo::ShouldBlockSetIsDeadWhenDowned(cfg, 0, false, 0, false, true, true, true, true, true));
    CHECK(!supremo::ShouldBlockSetIsDeadWhenDowned(cfg, 2, true,  0, false, true, true, true, true, true));
    CHECK(!supremo::ShouldBlockSetIsDeadWhenDowned(cfg, 2, false, 0, false, true, true, true, true, true));
    CHECK(!supremo::ShouldBlockSetIsDeadWhenDowned(cfg, 3, true,  0, false, true, true, true, true, true));
    CHECK(!supremo::ShouldBlockSetIsDeadWhenDowned(cfg, 3, false, 0, false, true, true, true, true, true));
    CHECK(!supremo::ShouldBlockSetIsDeadWhenDowned(cfg, 3, true,  1, false, true, true, true, true, true));
    CHECK(!supremo::ShouldBlockSetIsDeadWhenDowned(cfg, 3, false, 0, true,  true, true, true, true, true));

    // Downed (1) + null stim + bForce=0 (0x177c90d & 0x1710652)
    CHECK(supremo::ShouldBlockSetIsDeadWhenDowned(cfg, 1, true, 0, false, true, true,  false, false, false));
    CHECK(supremo::ShouldBlockSetIsDeadWhenDowned(cfg, 1, true, 0, false, true, false, true,  false, false));
    CHECK(supremo::ShouldBlockSetIsDeadWhenDowned(cfg, 1, true, 0, false, true, false, false, true,  false));
    CHECK(!supremo::ShouldBlockSetIsDeadWhenDowned(cfg, 1, true, 0, false, true,  false, false, false, false));
    CHECK(!supremo::ShouldBlockSetIsDeadWhenDowned(cfg, 1, true, 0, false, false, true,  true,  true,  true));
    CHECK(!supremo::ShouldBlockSetIsDeadWhenDowned(noWater, 1, true, 0, false, true, true, true, true, true));
    CHECK(!supremo::ShouldBlockSetIsDeadWhenDowned(noPrio,  1, true, 0, false, true, true, true, true, true));

    // Downed (1) + non-null stim + bForce=0 (e.g. 0x171059d drown / 0x1bf1550 bleedout timeout)
    CHECK(supremo::ShouldBlockSetIsDeadWhenDowned(cfg, 1, false, 0, false, true, true, false, false, true));
    CHECK(supremo::ShouldBlockSetIsDeadWhenDowned(cfg, 1, false, 0, false, true, true, false, true,  false));
    // After downed invul expires and not reviving -> allow genuine bleedout timeout (prevents softlock)
    CHECK(!supremo::ShouldBlockSetIsDeadWhenDowned(cfg, 1, false, 0, false, true, true, false, false, false));

    // Always-fatal stim (QTE / DeathZone) or bForce != 0 MUST NEVER be blocked
    CHECK(!supremo::ShouldBlockSetIsDeadWhenDowned(cfg, 1, true,  0, true,  true, true, true, true, true));
    CHECK(!supremo::ShouldBlockSetIsDeadWhenDowned(cfg, 1, false, 0, true,  true, true, true, true, true));
    CHECK(!supremo::ShouldBlockSetIsDeadWhenDowned(cfg, 1, true,  1, false, true, true, true, true, true));
    CHECK(!supremo::ShouldBlockSetIsDeadWhenDowned(cfg, 1, false, 1, false, true, true, true, true, true));

    // 5. ComputeClampedApplyDamage (overkill SetIsDead -> ApplyDamage @ 0x16b3e90)
    bool blocked = false;
    bool clamped = false;
    // Heal / zero damage MUST NEVER be blocked or clamped
    CHECK(supremo::ComputeClampedApplyDamage(cfg, 0, -50.0f, 200.0f, 100.0f, false, true, true, true, supremo::ReviveStimCause::Swimming, true, true, &blocked, &clamped) == -50.0f);
    CHECK(!blocked && !clamped);
    CHECK(supremo::ComputeClampedApplyDamage(cfg, 1, -50.0f, 0.0f, 100.0f, false, true, true, true, supremo::ReviveStimCause::Swimming, true, true, &blocked, &clamped) == -50.0f);
    CHECK(!blocked && !clamped);
    CHECK(supremo::ComputeClampedApplyDamage(cfg, 3, 0.0f, 0.0f, 100.0f, false, true, true, true, supremo::ReviveStimCause::Swimming, true, true, &blocked, &clamped) == 0.0f);
    CHECK(!blocked && !clamped);

    // Alive (0) overkill drowning damage (300 -> 200.05) clamped to preserve downed pool [0xF080]
    float r = supremo::ComputeClampedApplyDamage(cfg, 0, 300.0f, 200.0f, 100.0f, false, true, true, true, supremo::ReviveStimCause::Swimming, false, false, &blocked, &clamped);
    CHECK(!blocked && clamped && r > 200.049f && r < 200.051f);
    // Tiny downed pool (0.10) shrinks margin to downedPool * 0.25 = 0.025
    r = supremo::ComputeClampedApplyDamage(cfg, 0, 300.0f, 200.0f, 0.10f, false, true, true, true, supremo::ReviveStimCause::Swimming, false, false, &blocked, &clamped);
    CHECK(!blocked && clamped && r > 200.024f && r < 200.026f);
    // Alive (0) non-overkill damage (50 < 200) untouched
    r = supremo::ComputeClampedApplyDamage(cfg, 0, 50.0f, 200.0f, 100.0f, false, true, true, true, supremo::ReviveStimCause::Other, false, false, &blocked, &clamped);
    CHECK(!blocked && !clamped && r == 50.0f);
    // Alive (0) without charge / without self-revive / water override off / QTE / DeathZone -> untouched
    CHECK(supremo::ComputeClampedApplyDamage(cfg, 0, 300.0f, 200.0f, 100.0f, false, true, false, true, supremo::ReviveStimCause::Swimming, false, false, &blocked, &clamped) == 300.0f && !clamped);
    CHECK(supremo::ComputeClampedApplyDamage(cfg, 0, 300.0f, 200.0f, 100.0f, false, false, true, true, supremo::ReviveStimCause::Swimming, false, false, &blocked, &clamped) == 300.0f && !clamped);
    CHECK(supremo::ComputeClampedApplyDamage(noWater, 0, 300.0f, 200.0f, 100.0f, false, true, true, true, supremo::ReviveStimCause::Swimming, false, false, &blocked, &clamped) == 300.0f && !clamped);
    CHECK(supremo::ComputeClampedApplyDamage(cfg, 0, 300.0f, 200.0f, 100.0f, true, true, true, true, supremo::ReviveStimCause::QTE, false, false, &blocked, &clamped) == 300.0f && !clamped);
    CHECK(supremo::ComputeClampedApplyDamage(cfg, 0, 300.0f, 200.0f, 100.0f, true, true, true, true, supremo::ReviveStimCause::DeathZone, false, false, &blocked, &clamped) == 300.0f && !clamped);

    // Downed (1) positive damage blocked during invul or self-revive in progress; allowed after timeout
    CHECK(supremo::ComputeClampedApplyDamage(cfg, 1, 100.0f, 0.0f, 100.0f, false, true, true, true, supremo::ReviveStimCause::Other, true, false, &blocked, &clamped) == 0.0f && blocked);
    CHECK(supremo::ComputeClampedApplyDamage(cfg, 1, 100.0f, 0.0f, 100.0f, false, true, true, true, supremo::ReviveStimCause::Other, false, true, &blocked, &clamped) == 0.0f && blocked);
    CHECK(supremo::ComputeClampedApplyDamage(cfg, 1, 100.0f, 0.0f, 100.0f, false, true, true, true, supremo::ReviveStimCause::Other, false, false, &blocked, &clamped) == 100.0f && !blocked);
    CHECK(supremo::ComputeClampedApplyDamage(cfg, 1, 100.0f, 0.0f, 100.0f, true, true, true, true, supremo::ReviveStimCause::QTE, true, true, &blocked, &clamped) == 100.0f && !blocked);

    // Critical (3 = still alive grace buffer): never blocked unconditionally!
    CHECK(supremo::IsAliveLifeState(0));
    CHECK(supremo::IsAliveLifeState(3));
    CHECK(!supremo::IsAliveLifeState(1));
    CHECK(!supremo::IsAliveLifeState(2));
    bool critWaterAuto = false;
    // New save / no self-revive (exact log repro: 16.3f & 22.5f with invul=0, inProg=0) -> pass through
    CHECK(supremo::ComputeClampedApplyDamage(cfg, 3, 16.3f, 5.0f, 100.0f, false, false, false, true, supremo::ReviveStimCause::Other, false, false, &blocked, &clamped, false, &critWaterAuto) == 16.3f);
    CHECK(!blocked && !clamped && !critWaterAuto);
    CHECK(supremo::ComputeClampedApplyDamage(cfg, 3, 22.5f, 5.0f, 100.0f, false, false, false, true, supremo::ReviveStimCause::Other, false, false, &blocked, &clamped, false, &critWaterAuto) == 22.5f);
    CHECK(!blocked && !clamped && !critWaterAuto);
    // Has self-revive, Supremo NOT ready -> pass through
    CHECK(supremo::ComputeClampedApplyDamage(cfg, 3, 22.5f, 5.0f, 100.0f, false, true, false, true, supremo::ReviveStimCause::Other, false, false, &blocked, &clamped, false, &critWaterAuto) == 22.5f);
    CHECK(!blocked && !clamped && !critWaterAuto);
    // Has self-revive & Supremo ready, non-lethal hit (2.0 < 5.0) -> pass through
    CHECK(supremo::ComputeClampedApplyDamage(cfg, 3, 2.0f, 5.0f, 100.0f, false, true, true, true, supremo::ReviveStimCause::Other, false, false, &blocked, &clamped, false, &critWaterAuto) == 2.0f);
    CHECK(!blocked && !clamped && !critWaterAuto);
    // Has self-revive & Supremo ready, on-land overkill (300.0 > 5.05) -> clamp to 5.05
    r = supremo::ComputeClampedApplyDamage(cfg, 3, 300.0f, 5.0f, 100.0f, false, true, true, true, supremo::ReviveStimCause::Other, false, false, &blocked, &clamped, false, &critWaterAuto);
    CHECK(!blocked && clamped && !critWaterAuto && r > 5.049f && r < 5.051f);
    // Has self-revive & Supremo ready, swimming lethal (300.0 >= 5.0) -> clamp to 4.0 and waterAutoSelfRevive
    r = supremo::ComputeClampedApplyDamage(cfg, 3, 300.0f, 5.0f, 100.0f, false, true, true, true, supremo::ReviveStimCause::Swimming, false, false, &blocked, &clamped, true, &critWaterAuto);
    CHECK(!blocked && clamped && critWaterAuto && r > 3.99f && r < 4.01f);
    // Heal / QTE / DeathZone on Critical (3) -> untouched
    CHECK(supremo::ComputeClampedApplyDamage(cfg, 3, -50.0f, 5.0f, 100.0f, false, true, true, true, supremo::ReviveStimCause::Other, true, true, &blocked, &clamped, false, &critWaterAuto) == -50.0f);
    CHECK(!blocked && !clamped && !critWaterAuto);
    CHECK(supremo::ComputeClampedApplyDamage(cfg, 3, 100.0f, 5.0f, 100.0f, true, true, true, true, supremo::ReviveStimCause::QTE, true, true, &blocked, &clamped, false, &critWaterAuto) == 100.0f);
    CHECK(!blocked && !clamped && !critWaterAuto);
    CHECK(supremo::ComputeClampedApplyDamage(cfg, 3, 100.0f, 5.0f, 100.0f, true, true, true, true, supremo::ReviveStimCause::DeathZone, true, true, &blocked, &clamped, false, &critWaterAuto) == 100.0f);
    CHECK(!blocked && !clamped && !critWaterAuto);

    // 6. Swimming auto-self-revive (avoids ground-only CStateDown softlock on shore!)
    bool waterAuto = false;
    // Lethal drowning hit while swimming (1825 >= 225) -> leave 1.0 HP (224.0 dmg) and trigger StartSuper
    r = supremo::ComputeClampedApplyDamage(cfg, 0, 1825.0f, 225.0f, 1600.0f, false, true, true, true, supremo::ReviveStimCause::Swimming, false, false, &blocked, &clamped, true, &waterAuto);
    CHECK(!blocked && clamped && waterAuto && r > 223.99f && r < 224.01f);
    // Exact lethal damage (raw == alive == 225.0) while swimming also triggers water auto-self-revive
    r = supremo::ComputeClampedApplyDamage(cfg, 0, 225.0f, 225.0f, 1600.0f, false, true, true, true, supremo::ReviveStimCause::Swimming, false, false, &blocked, &clamped, true, &waterAuto);
    CHECK(!blocked && clamped && waterAuto && r > 223.99f && r < 224.01f);
    // Already at <= 1.0 HP while swimming -> clamp damage to 0.0 and trigger water auto-self-revive
    r = supremo::ComputeClampedApplyDamage(cfg, 0, 10.0f, 1.0f, 1600.0f, false, true, true, true, supremo::ReviveStimCause::Swimming, false, false, &blocked, &clamped, true, &waterAuto);
    CHECK(!blocked && clamped && waterAuto && r == 0.0f);
    // Non-lethal hit while swimming (50 < 225) -> untouched, no auto-self-revive
    r = supremo::ComputeClampedApplyDamage(cfg, 0, 50.0f, 225.0f, 1600.0f, false, true, true, true, supremo::ReviveStimCause::Swimming, false, false, &blocked, &clamped, true, &waterAuto);
    CHECK(!blocked && !clamped && !waterAuto && r == 50.0f);
    // Uncharged / no self-revive / overrideDrownAndSwim=false / QTE / DeathZone while swimming -> untouched (normal death!)
    CHECK(supremo::ComputeClampedApplyDamage(cfg, 0, 1825.0f, 225.0f, 1600.0f, false, true, false, true, supremo::ReviveStimCause::Swimming, false, false, &blocked, &clamped, true, &waterAuto) == 1825.0f && !waterAuto);
    CHECK(supremo::ComputeClampedApplyDamage(cfg, 0, 1825.0f, 225.0f, 1600.0f, false, false, true, true, supremo::ReviveStimCause::Swimming, false, false, &blocked, &clamped, true, &waterAuto) == 1825.0f && !waterAuto);
    CHECK(supremo::ComputeClampedApplyDamage(noWater, 0, 1825.0f, 225.0f, 1600.0f, false, true, true, true, supremo::ReviveStimCause::Swimming, false, false, &blocked, &clamped, true, &waterAuto) == 1825.0f && !waterAuto);
    CHECK(supremo::ComputeClampedApplyDamage(cfg, 0, 1825.0f, 225.0f, 1600.0f, true, true, true, true, supremo::ReviveStimCause::QTE, false, false, &blocked, &clamped, true, &waterAuto) == 1825.0f && !waterAuto);
    CHECK(supremo::ComputeClampedApplyDamage(cfg, 0, 1825.0f, 225.0f, 1600.0f, true, true, true, true, supremo::ReviveStimCause::DeathZone, false, false, &blocked, &clamped, true, &waterAuto) == 1825.0f && !waterAuto);
    // On land (isSwimming=false) -> clamps to alive + 0.05 (200.05), waterAuto stays false!
    r = supremo::ComputeClampedApplyDamage(cfg, 0, 300.0f, 200.0f, 100.0f, false, true, true, true, supremo::ReviveStimCause::Other, false, false, &blocked, &clamped, false, &waterAuto);
    CHECK(!blocked && clamped && !waterAuto && r > 200.049f && r < 200.051f);
}

void TestLifecycleAndHotPathDecisions() {
    // 1. EvaluateRetiredAbilityWave
    CHECK(supremo::EvaluateRetiredAbilityWave(false, 0x1000, false, 0.0, 3.0) == supremo::RetiredWaveDisposition::DestroyWaveCleared);
    CHECK(supremo::EvaluateRetiredAbilityWave(true,  0,      false, 0.0, 3.0) == supremo::RetiredWaveDisposition::DestroyWaveCleared);
    CHECK(supremo::EvaluateRetiredAbilityWave(true,  0x1000, true,  0.0, 3.0) == supremo::RetiredWaveDisposition::DestroyWaveCompletedFlag);
    CHECK(supremo::EvaluateRetiredAbilityWave(true,  0x1000, false, 2.99, 3.0) == supremo::RetiredWaveDisposition::KeepWaiting);
    CHECK(supremo::EvaluateRetiredAbilityWave(true,  0x1000, false, 3.00, 3.0) == supremo::RetiredWaveDisposition::DestroyTimeoutCancel);
    CHECK(supremo::EvaluateRetiredAbilityWave(true,  0x1000, false, 5.50, 3.0) == supremo::RetiredWaveDisposition::DestroyTimeoutCancel);

    // 2. ShouldPollGamepadCancel
    supremo::ModConfig cfg{};
    CHECK(!supremo::ShouldPollGamepadCancel(cfg, true,  false, false));
    CHECK(!supremo::ShouldPollGamepadCancel(cfg, false, true,  false));
    CHECK(!supremo::ShouldPollGamepadCancel(cfg, false, false, true));
    CHECK(supremo::ShouldPollGamepadCancel(cfg,  true,  true,  false));
    CHECK(supremo::ShouldPollGamepadCancel(cfg,  true,  false, true));
    CHECK(supremo::ShouldPollGamepadCancel(cfg,  true,  true,  true));
    supremo::ModConfig noPad = cfg;
    noPad.manualCancelGamepadCombo = false;
    CHECK(!supremo::ShouldPollGamepadCancel(noPad, true, true, true));
}

void TestCoopLocalPlayerFilter() {
    // CLocalPlayerManager available & non-empty -> authoritative (even if PlayerService disagrees)
    CHECK(supremo::EvaluateIsLocalPlayerEntity(true,  true,  true,  false, false, false));
    CHECK(supremo::EvaluateIsLocalPlayerEntity(true,  true,  true,  true,  true,  false));
    CHECK(!supremo::EvaluateIsLocalPlayerEntity(true, true,  false, true,  true,  true));
    CHECK(!supremo::EvaluateIsLocalPlayerEntity(true, true,  false, false, false, false));

    // CLocalPlayerManager missing or empty -> fallback to PlayerService
    CHECK(supremo::EvaluateIsLocalPlayerEntity(false, false, false, true,  true,  true));
    CHECK(!supremo::EvaluateIsLocalPlayerEntity(false, false, false, true, true,  false));
    CHECK(supremo::EvaluateIsLocalPlayerEntity(true,  false, false, true,  true,  true));
    CHECK(!supremo::EvaluateIsLocalPlayerEntity(true, false, true,  true,  true,  false));

    // Neither manager/service ready -> fail closed (false)
    CHECK(!supremo::EvaluateIsLocalPlayerEntity(false, false, false, false, false, false));
    CHECK(!supremo::EvaluateIsLocalPlayerEntity(true,  false, true,  false, false, true));
    CHECK(!supremo::EvaluateIsLocalPlayerEntity(false, false, true,  true,  false, true));

    // ShouldSelfHealNoFireJetpack matrix (both players install identical SupremoOverhaul_Base.a3)
    CHECK(supremo::ShouldSelfHealNoFireJetpack(true,  false, false, true,  supremo::kGadgetJetpackNoFire));   // Singleplayer
    CHECK(supremo::ShouldSelfHealNoFireJetpack(true,  true,  true,  true,  supremo::kGadgetJetpackNoFire));   // Co-op Host
    CHECK(supremo::ShouldSelfHealNoFireJetpack(true,  true,  false, true,  supremo::kGadgetJetpackNoFire));   // Co-op Client (same mod)
    CHECK(!supremo::ShouldSelfHealNoFireJetpack(false,false, false, true,  supremo::kGadgetJetpackNoFire));   // Remote player forbidden
    CHECK(!supremo::ShouldSelfHealNoFireJetpack(true, false, true,  true,  supremo::kGadgetJetpackVanilla));  // Vanilla Furioso untouched
    CHECK(!supremo::ShouldSelfHealNoFireJetpack(true, false, true,  false, supremo::kGadgetJetpackNoFire));   // Invalid descriptor forbidden

    // ShouldInvokeStartSuperViaRpc matrix
    CHECK(supremo::ShouldInvokeStartSuperViaRpc(true,  false, true));    // Co-op Client -> RPC
    CHECK(!supremo::ShouldInvokeStartSuperViaRpc(true, true,  false));   // Co-op Host -> direct
    CHECK(!supremo::ShouldInvokeStartSuperViaRpc(false,false, false));   // Singleplayer -> direct
    CHECK(!supremo::ShouldInvokeStartSuperViaRpc(true, true,  true));    // Master wins over replica bit

    // ShouldPreserveClientCooldownOnLateStopSync matrix
    CHECK(supremo::ShouldPreserveClientCooldownOnLateStopSync(true,  0, 0, true,  25.0, 10.0, 110.0f, 140.0f));  // Late stop pushes readyTime forward
    CHECK(!supremo::ShouldPreserveClientCooldownOnLateStopSync(true, 0, 0, true,  25.0, 10.0, 110.0f, 110.2f));  // Already matching within 0.5s
    CHECK(!supremo::ShouldPreserveClientCooldownOnLateStopSync(true, 0, 0, false, 25.0, 10.0, 110.0f, 140.0f));  // Local was still active (natural stop)
    CHECK(!supremo::ShouldPreserveClientCooldownOnLateStopSync(false,0, 0, true,  25.0, 10.0, 110.0f, 140.0f));  // Remote player ignored
    CHECK(!supremo::ShouldPreserveClientCooldownOnLateStopSync(true, 1, 0, true,  25.0, 10.0, 110.0f, 140.0f));  // Not a stop packet
    CHECK(!supremo::ShouldPreserveClientCooldownOnLateStopSync(true, 0, 1, true,  25.0, 10.0, 110.0f, 140.0f));  // Start bit set
    CHECK(!supremo::ShouldPreserveClientCooldownOnLateStopSync(true, 0, 0, true,  55.0, 10.0, 110.0f, 140.0f));  // Past 40s window
    CHECK(!supremo::ShouldPreserveClientCooldownOnLateStopSync(true, 0, 0, true,  25.0, -100.0, 110.0f, 140.0f));// Never manually cancelled

    // GetMedicSalvoStageTimeoutSeconds
    CHECK(supremo::GetMedicSalvoStageTimeoutSeconds(false) == 1.50);
    CHECK(supremo::GetMedicSalvoStageTimeoutSeconds(true) == 2.20);

    // ShouldTriggerClientReplicatedSuper matrix
    CHECK(supremo::ShouldTriggerClientReplicatedSuper(true,  1, 1, 10.0,  9.4));   // Local start after >= 0.5s
    CHECK(!supremo::ShouldTriggerClientReplicatedSuper(true, 1, 1, 10.0,  9.6));   // Debounce < 0.5s
    CHECK(!supremo::ShouldTriggerClientReplicatedSuper(false,1, 1, 10.0,  0.0));   // Remote player ignored
    CHECK(!supremo::ShouldTriggerClientReplicatedSuper(true, 0, 1, 10.0,  0.0));   // Inactive ignored
    CHECK(!supremo::ShouldTriggerClientReplicatedSuper(true, 1, 0, 10.0,  0.0));   // Non-start update ignored
}

void TestHookMemorySafety() {
    CHECK(!hook::IsReadableMemory(0, sizeof(uint64_t)));
    CHECK(!hook::IsReadableMemory(0x100, sizeof(uint64_t)));
    CHECK(!hook::IsReadableMemory(0xFFFF, sizeof(uint64_t)));
    CHECK(!hook::IsWritableMemory(0, sizeof(uint64_t)));
    CHECK(!hook::IsWritableMemory(0x100, sizeof(uint64_t)));
    CHECK(!hook::IsWritableMemory(0xFFFF, sizeof(uint64_t)));

    uint64_t stackVal = 0x1122334455667788ULL;
    uint64_t outVal = 0;
    CHECK(hook::IsReadableMemory(reinterpret_cast<uintptr_t>(&stackVal), sizeof(stackVal)));
    CHECK(hook::IsWritableMemory(reinterpret_cast<uintptr_t>(&stackVal), sizeof(stackVal)));
    CHECK(hook::SafeRead(reinterpret_cast<uintptr_t>(&stackVal), outVal) && outVal == 0x1122334455667788ULL);
    CHECK(hook::SafeWrite<uint64_t>(reinterpret_cast<uintptr_t>(&stackVal), 0xCAFEBABE12345678ULL));
    CHECK(stackVal == 0xCAFEBABE12345678ULL);

    void* page = VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    CHECK(page != nullptr);
    if (page) {
        uint32_t seed = 0xDEADBEEFU;
        std::memcpy(page, &seed, sizeof(seed));
        DWORD oldProt = 0;
        CHECK(VirtualProtect(page, 4096, PAGE_READONLY, &oldProt) != 0);
        const uintptr_t addr = reinterpret_cast<uintptr_t>(page);
        uint32_t roOut = 0;
        CHECK(hook::IsReadableMemory(addr, sizeof(roOut)));
        CHECK(hook::SafeRead(addr, roOut) && roOut == 0xDEADBEEFU);
        CHECK(!hook::IsWritableMemory(addr, sizeof(roOut)));
        CHECK(!hook::SafeWrite<uint32_t>(addr, 0x12345678U));
        CHECK(*reinterpret_cast<const uint32_t*>(page) == 0xDEADBEEFU);
        VirtualFree(page, 0, MEM_RELEASE);
    }
    std::printf("  [PASS] HookMemorySafety\n");
}

static uintptr_t __fastcall DummyRipHookDetour(uintptr_t) {
    return 0xABCDEF0123456789ULL;
}

void TestCrossBuildSymbolResolverAndRipHook() {
    // Build a synthetic shifted module memory block simulating a Steam recompiled build
    constexpr size_t kBufSize = 0x2000;
    auto* buf = static_cast<uint8_t*>(VirtualAlloc(nullptr, kBufSize, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    CHECK(buf != nullptr);
    if (!buf) return;
    std::memset(buf, 0xCC, kBufSize);

    const uintptr_t base = reinterpret_cast<uintptr_t>(buf);
    symres::ModuleCodeView view{};
    view.moduleBase = base;
    view.imageSize  = kBufSize;
    view.codeStart  = base;
    view.codeSize   = 0x1000;

    // 1. DirectSig shifted by +0x320 from hintRva (0x0100 -> 0x0420)
    const uint8_t patDirect[8]  = { 0x48, 0x89, 0x5C, 0x24, 0x18, 0x57, 0x48, 0xB8 };
    const uint8_t maskDirect[8] = { 1, 1, 1, 1, 1, 1, 1, 1 };
    symres::DirectSig dsig{ "ShiftedFn", 0x100, patDirect, maskDirect, 8 };
    std::memcpy(buf + 0x420, patDirect, 8);
    size_t cnt = 0; bool fast = true;
    uintptr_t res = symres::ResolveDirect(view, dsig, &cnt, &fast);
    CHECK(res == base + 0x420 && cnt == 1 && !fast);

    // 0 matches -> fail closed (0)
    std::memset(buf + 0x420, 0xCC, 8);
    CHECK(symres::ResolveDirect(view, dsig, &cnt, &fast) == 0 && cnt == 0);

    // 2 duplicate matches -> fail closed (0)
    std::memcpy(buf + 0x420, patDirect, 8);
    std::memcpy(buf + 0x520, patDirect, 8);
    CHECK(symres::ResolveDirect(view, dsig, &cnt, &fast) == 0 && cnt == 2);
    std::memset(buf + 0x520, 0xCC, 8);

    // 2. CallXrefSig with masked rel32 -> exact shifted callee
    const uintptr_t calleeAddr = base + 0x600;
    const uint8_t calleeBytes[6] = { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x20 };
    const uint8_t calleeMask[6]  = { 1, 1, 1, 1, 1, 1 };
    std::memcpy(reinterpret_cast<void*>(calleeAddr), calleeBytes, 6);

    uint8_t callerBytes[12] = { 0x48, 0x8B, 0xCB, 0xE8, 0, 0, 0, 0, 0x84, 0xC0, 0x74, 0x05 };
    const uint8_t callerMask[12] = { 1, 1, 1, 1, 0, 0, 0, 0, 1, 1, 1, 1 };
    const uintptr_t callerAddr = base + 0x700;
    const int32_t callRel = static_cast<int32_t>(static_cast<intptr_t>(calleeAddr) - static_cast<intptr_t>(callerAddr + 3 + 5));
    std::memcpy(callerBytes + 4, &callRel, 4);
    std::memcpy(reinterpret_cast<void*>(callerAddr), callerBytes, sizeof(callerBytes));
    // Mutate rel32 inside pattern to prove wildcard matching works
    uint8_t callerPat[12]{};
    std::memcpy(callerPat, callerBytes, 12);
    callerPat[4] ^= 0xFF; callerPat[5] ^= 0xAA;
    symres::CallXrefSig csig{ "Callee", 0x100, callerPat, callerMask, 12, 3, 0x120, calleeBytes, calleeMask, 6 };
    CHECK(symres::ResolveCallTarget(view, csig, &cnt, &fast) == calleeAddr && cnt == 1 && !fast);

    // 3. RipXrefSig -> shifted global in data half (0x1200)
    const uintptr_t globAddr = base + 0x1200;
    const uint64_t magicVal = 0x1122334455667788ULL;
    std::memcpy(reinterpret_cast<void*>(globAddr), &magicVal, 8);
    uint8_t ripBytes[11] = { 0x48, 0x8B, 0x05, 0, 0, 0, 0, 0x48, 0x85, 0xC0, 0xC3 };
    const uint8_t ripMask[11] = { 1, 1, 1, 0, 0, 0, 0, 1, 1, 1, 1 };
    const uintptr_t ripSite = base + 0x800;
    const int32_t ripDisp = static_cast<int32_t>(static_cast<intptr_t>(globAddr) - static_cast<intptr_t>(ripSite + 7));
    std::memcpy(ripBytes + 3, &ripDisp, 4);
    std::memcpy(reinterpret_cast<void*>(ripSite), ripBytes, 11);
    uint8_t ripPat[11]{};
    std::memcpy(ripPat, ripBytes, 11);
    ripPat[3] ^= 0x55;
    symres::RipXrefSig rsig{ "Global", 0x080, ripPat, ripMask, 11, 3, 7, 0x1500 };
    CHECK(symres::ResolveRipTarget(view, rsig, &cnt, &fast) == globAddr && cnt == 1 && !fast);

    // 4. CStateVbSig -> valid vbtable {0, 0x28}
    const uintptr_t vbAddr = base + 0x1400;
    const int32_t vbData[2] = { 0, 0x28 };
    std::memcpy(reinterpret_cast<void*>(vbAddr), vbData, sizeof(vbData));
    const uintptr_t leaAddr = base + 0x900;
    uint8_t leaBytes[11] = { 0x48, 0x8D, 0x05, 0, 0, 0, 0, 0x48, 0x89, 0x41, 0x20 };
    const int32_t vbDisp = static_cast<int32_t>(static_cast<intptr_t>(vbAddr) - static_cast<intptr_t>(leaAddr + 7));
    std::memcpy(leaBytes + 3, &vbDisp, 4);
    std::memcpy(reinterpret_cast<void*>(leaAddr), leaBytes, 11);
    const uintptr_t tailAddr = base + 0x940;
    const uint8_t tailBytes[8] = { 0x48, 0x89, 0x7B, 0x70, 0x48, 0x89, 0x7B, 0x78 };
    const uint8_t tailMask[8]  = { 1, 1, 1, 1, 1, 1, 1, 1 };
    std::memcpy(reinterpret_cast<void*>(tailAddr), tailBytes, 8);
    symres::CStateVbSig vsig{ "VbState", 0x200, tailBytes, tailMask, 8, -0x40, 0x1800 };
    CHECK(symres::ResolveCStateVbTable(view, vsig, &cnt, &fast) == vbAddr && cnt == 1);

    // 5. ResolveVtableSlot
    const uintptr_t vtAddr = base + 0x1500;
    std::memcpy(reinterpret_cast<void*>(vtAddr + 10 * 8), &calleeAddr, 8);
    CHECK(symres::ResolveVtableSlot(view, vtAddr, 10, calleeBytes, calleeMask, 6) == calleeAddr);

    // 6. InstallWithRipMovRax accepts shifted disp32 when ripTarget == expectedRipTarget, rejects mismatch
    const uintptr_t fnAddr = base + 0xA00;
    uint8_t fnBytes[25] = {
        0x48, 0x89, 0x5C, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20,
        0x48, 0x8B, 0x05, 0, 0, 0, 0,
        0x48, 0x8B, 0x5C, 0x24, 0x10, 0x48, 0x83, 0xC4
    };
    const int32_t fnDisp = static_cast<int32_t>(static_cast<intptr_t>(globAddr) - static_cast<intptr_t>(fnAddr + 17));
    std::memcpy(fnBytes + 13, &fnDisp, 4);
    std::memcpy(reinterpret_cast<void*>(fnAddr), fnBytes, 25);
    buf[0xA19] = 0x20;
    buf[0xA1A] = 0x5F;
    buf[0xA1B] = 0xC3;

    // Pretend expectedPrologue came from a DIFFERENT build (different disp32 bytes!)
    uint8_t expectedFromOtherBuild[17]{};
    std::memcpy(expectedFromOtherBuild, fnBytes, 17);
    expectedFromOtherBuild[13] ^= 0xFF;
    expectedFromOtherBuild[14] ^= 0x77;

    hook::HookEntry hkBad{};
    void* origBad = nullptr;
    CHECK(!hook::InstallWithRipMovRax(
        hkBad, "RipBad", fnAddr, expectedFromOtherBuild, 10, 0, base + 0x1300,
        reinterpret_cast<void*>(&DummyRipHookDetour), &origBad));

    hook::HookEntry hkOk{};
    using PFN_RipFn = uintptr_t(__fastcall*)(uintptr_t);
    PFN_RipFn origFn = nullptr;
    char err[128]{};
    CHECK(hook::InstallWithRipMovRax(
        hkOk, "RipOk", fnAddr, expectedFromOtherBuild, 10, 0, globAddr,
        reinterpret_cast<void*>(&DummyRipHookDetour), reinterpret_cast<void**>(&origFn), err, sizeof(err)));
    CHECK(reinterpret_cast<PFN_RipFn>(fnAddr)(0) == 0xABCDEF0123456789ULL);
    CHECK(origFn != nullptr && origFn(0) == magicVal);
    hook::Uninstall(hkOk);

    // 7. SelectMainCodeSection ignores Denuvo randomized names & avoids 380 MB RWX .xdata
    {
        IMAGE_SECTION_HEADER secs[6]{};
        std::memcpy(secs[0].Name, ".xK9\0\0\0\0", 8);
        secs[0].VirtualAddress = 0x1000;
        secs[0].Misc.VirtualSize = 0x0575BC00;
        secs[0].Characteristics = 0x60000020; // RX
        std::memcpy(secs[1].Name, ".code\0\0\0", 8);
        secs[1].VirtualAddress = 0x0575D000;
        secs[1].Misc.VirtualSize = 0x010E4000;
        secs[1].Characteristics = 0x40000040;
        std::memcpy(secs[2].Name, ".xcode\0\0", 8);
        secs[2].VirtualAddress = 0x06841000;
        secs[2].Misc.VirtualSize = 0x00910000;
        secs[2].Characteristics = 0xC0000040;
        std::memcpy(secs[3].Name, ".debug\0\0", 8);
        secs[3].VirtualAddress = 0x07151000;
        secs[3].Misc.VirtualSize = 0x00579000;
        secs[3].Characteristics = 0x40000040;
        std::memcpy(secs[4].Name, ".edata\0\0", 8);
        secs[4].VirtualAddress = 0x076CA000;
        secs[4].Misc.VirtualSize = 0x0000A000;
        secs[4].Characteristics = 0x40000040;
        std::memcpy(secs[5].Name, ".xdata\0\0", 8);
        secs[5].VirtualAddress = 0x076D4000;
        secs[5].Misc.VirtualSize = 0x16ADEB15;
        secs[5].Characteristics = 0xE0000020; // RWX Denuvo VM

        size_t idx = 99, sz = 0;
        CHECK(symres::SelectMainCodeSection(secs, 6, 0x1FB64000, idx, sz) && idx == 0 && sz == 0x0575BC00);

        // Even if section 0 at VA=0x1000 is RWX, Priority 1 still selects it
        secs[0].Characteristics = 0xE0000020;
        CHECK(symres::SelectMainCodeSection(secs, 6, 0x1FB64000, idx, sz) && idx == 0 && sz == 0x0575BC00);

        // Even if section 0 is not at VA=0x1000, Priority 2 prefers RX over larger RWX .xdata
        secs[0].VirtualAddress = 0x2000;
        secs[0].Characteristics = 0x60000020;
        CHECK(symres::SelectMainCodeSection(secs, 6, 0x1FB64000, idx, sz) && idx == 0 && sz == 0x0575BC00);
    }

    // 8. Guard/NOACCESS-safe chunked FindUniquePattern scan
    {
        auto* guardBuf = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x3000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
        CHECK(guardBuf != nullptr);
        if (guardBuf) {
            std::memset(guardBuf, 0xCC, 0x3000);
            const uint8_t patGuard[8]  = { 0x48, 0x89, 0x5C, 0x24, 0x20, 0x55, 0x56, 0x57 };
            const uint8_t maskGuard[8] = { 1, 1, 1, 1, 1, 1, 1, 1 };
            std::memcpy(guardBuf + 0x2100, patGuard, 8);
            DWORD oldProt = 0;
            CHECK(VirtualProtect(guardBuf + 0x1000, 0x1000, PAGE_NOACCESS, &oldProt) != 0);

            symres::ModuleCodeView gview{};
            gview.moduleBase = reinterpret_cast<uintptr_t>(guardBuf);
            gview.imageSize  = 0x3000;
            gview.codeStart  = reinterpret_cast<uintptr_t>(guardBuf);
            gview.codeSize   = 0x3000;
            symres::DirectSig gsig{ "GuardSafe", 0x0100, patGuard, maskGuard, 8 };
            size_t gcnt = 0; bool gfast = true;
            const uintptr_t gres = symres::ResolveDirect(gview, gsig, &gcnt, &gfast);
            CHECK(gres == reinterpret_cast<uintptr_t>(guardBuf) + 0x2100 && gcnt == 1 && !gfast);

            VirtualProtect(guardBuf + 0x1000, 0x1000, PAGE_READWRITE, &oldProt);
            VirtualFree(guardBuf, 0, MEM_RELEASE);
        }
    }

    VirtualFree(buf, 0, MEM_RELEASE);
}

void TestPassiveGadgetDeadlockSelfHeal() {
    using supremo::PassiveHealAction;
    const uint64_t noFire = supremo::kGadgetJetpackNoFire;
    const uint64_t vanilla = supremo::kGadgetJetpackVanilla;

    // 1. Healthy (in item map AND equipped in slot 0x14) -> None
    CHECK(supremo::EvaluatePassiveGadgetHealAction(true, true, true, true, noFire, noFire, true, true) == PassiveHealAction::None);
    CHECK(supremo::EvaluatePassiveGadgetHealAction(true, true, true, true, noFire, noFire, true, false) == PassiveHealAction::None);

    // 2. Missing from both item map and pockets -> AddThenEquip
    CHECK(supremo::EvaluatePassiveGadgetHealAction(true, true, true, true, noFire, 0, false, false) == PassiveHealAction::AddThenEquip);
    CHECK(supremo::EvaluatePassiveGadgetHealAction(true, true, false, true, noFire, vanilla, false, false) == PassiveHealAction::AddThenEquip);

    // 3. Zombie pocket deadlock (present in pockets[20][0], missing from inv+0x1F8 item map) -> DirectMapInsertThenEquip
    CHECK(supremo::EvaluatePassiveGadgetHealAction(true, true, true, true, noFire, 0, false, true) == PassiveHealAction::DirectMapInsertThenEquip);
    CHECK(supremo::EvaluatePassiveGadgetHealAction(true, true, true, true, noFire, noFire, false, true) == PassiveHealAction::DirectMapInsertThenEquip);
    CHECK(supremo::EvaluatePassiveGadgetHealAction(true, false, false, true, noFire, 0, false, true) == PassiveHealAction::DirectMapInsertThenEquip);

    // 4. Present in item map, but not equipped in slot 0x14 -> EquipOnly
    CHECK(supremo::EvaluatePassiveGadgetHealAction(true, true, true, true, noFire, 0, true, true) == PassiveHealAction::EquipOnly);
    CHECK(supremo::EvaluatePassiveGadgetHealAction(true, true, true, true, noFire, vanilla, true, false) == PassiveHealAction::EquipOnly);

    // 5. Non-local, invalid descriptor, or non-NoFire gadget (e.g. Furioso vanilla Jetpack) -> None
    CHECK(supremo::EvaluatePassiveGadgetHealAction(false, true, true, true, noFire, 0, false, true) == PassiveHealAction::None);
    CHECK(supremo::EvaluatePassiveGadgetHealAction(true, true, true, false, noFire, 0, false, true) == PassiveHealAction::None);
    CHECK(supremo::EvaluatePassiveGadgetHealAction(true, true, true, true, vanilla, 0, false, false) == PassiveHealAction::None);
}

void TestFuriosoMedicParityDecisions() {
    CHECK(supremo::IsMedicComboBackpack(supremo::kBpMedic));
    CHECK(supremo::IsMedicComboBackpack(supremo::kBpFurioso));
    CHECK(!supremo::IsMedicComboBackpack(supremo::kBpTriada));
    CHECK(!supremo::IsMedicComboBackpack(supremo::kBpExterminador));
    CHECK(!supremo::IsMedicComboBackpack(supremo::kBpVolta));
    CHECK(!supremo::IsMedicComboBackpack(supremo::kBpGladiador));
    CHECK(!supremo::IsMedicComboBackpack(supremo::kBpFantasma));

    CHECK(supremo::NeedsAuxMedicAreaHeal(supremo::kBpTriada));
    CHECK(supremo::NeedsAuxMedicAreaHeal(supremo::kBpFurioso));
    CHECK(!supremo::NeedsAuxMedicAreaHeal(supremo::kBpMedic));
    CHECK(!supremo::NeedsAuxMedicAreaHeal(supremo::kBpExterminador));
}

void TestDownedSoftlockFixDecisions() {
    using supremo::DownedSelfReviveAction;
    supremo::ModConfig cfg{};
    cfg.enablePriorityOverride = true;

    // 1. ShouldOverrideCanTriggerSuperWhenDowned
    CHECK(!supremo::ShouldOverrideCanTriggerSuperWhenDowned(cfg, true, true, true, false, true, true, true));
    CHECK(!supremo::ShouldOverrideCanTriggerSuperWhenDowned(cfg, true, true, true, false, false, false, true));
    CHECK(!supremo::ShouldOverrideCanTriggerSuperWhenDowned(cfg, true, true, true, false, false, true, false));
    CHECK(supremo::ShouldOverrideCanTriggerSuperWhenDowned(cfg, true, true, true, false, false, true, true));
    CHECK(supremo::ShouldOverrideCanTriggerSuperWhenDowned(cfg, true, true, true, true, true, false, false));

    // 2. EvaluateDownedSelfReviveAction
    // Early land press while entering knockdown or perms denied -> None (even after 1.0s)
    CHECK(supremo::EvaluateDownedSelfReviveAction(
        true, false, false, true, true, false, true, true, false, false, false, true, 10.0, 0.0, 11.0)
        == DownedSelfReviveAction::None);
    CHECK(supremo::EvaluateDownedSelfReviveAction(
        true, false, false, true, true, false, true, false, true, false, false, true, 10.0, 0.0, 11.0)
        == DownedSelfReviveAction::None);
    // Early land press once settled and trigger 0x75 missing -> PushVanillaSelfReviveTrigger
    CHECK(supremo::EvaluateDownedSelfReviveAction(
        true, false, false, true, true, false, true, false, true, true, false, true, 10.0, 10.8, 10.8)
        == DownedSelfReviveAction::PushVanillaSelfReviveTrigger);
    // Normal land press (hasTrigger75=true) must NOT prematurely fallback at 0.31s / 1.5s / 2.4s
    CHECK(supremo::EvaluateDownedSelfReviveAction(
        true, false, false, true, true, false, true, false, true, true, true, false, 10.0, 10.0, 10.31)
        == DownedSelfReviveAction::None);
    CHECK(supremo::EvaluateDownedSelfReviveAction(
        true, false, false, true, true, false, true, false, true, true, true, false, 10.0, 10.0, 11.5)
        == DownedSelfReviveAction::None);
    CHECK(supremo::EvaluateDownedSelfReviveAction(
        true, false, false, true, true, false, true, false, true, true, true, false, 10.0, 10.0, 12.4)
        == DownedSelfReviveAction::None);
    // Already in CStateSuper (0xF8) -> None regardless of elapsed time
    CHECK(supremo::EvaluateDownedSelfReviveAction(
        true, false, true, true, true, false, true, false, true, true, true, false, 10.0, 10.0, 20.0)
        == DownedSelfReviveAction::None);
    // Genuine land stall (>= 2.50s ready while still not in CStateSuper) -> TriggerStartSuperDirect
    CHECK(supremo::EvaluateDownedSelfReviveAction(
        true, false, false, true, true, false, true, false, true, true, true, false, 10.0, 10.0, 12.50)
        == DownedSelfReviveAction::TriggerStartSuperDirect);
    // Water/swimming keeps 0.30s fast fallback
    CHECK(supremo::EvaluateDownedSelfReviveAction(
        true, false, false, true, true, true, true, false, false, false, false, true, 10.0, 0.0, 10.29)
        == DownedSelfReviveAction::None);
    CHECK(supremo::EvaluateDownedSelfReviveAction(
        true, false, false, true, true, true, true, false, false, false, false, true, 10.0, 0.0, 10.30)
        == DownedSelfReviveAction::TriggerStartSuperDirect);

    // 3. ShouldInvokeDirectRequestReviveFallback
    CHECK(!supremo::ShouldInvokeDirectRequestReviveFallback(true, true, false, false, false, 10.0, 11.0));
    CHECK(!supremo::ShouldInvokeDirectRequestReviveFallback(true, false, true, false, false, 10.0, 11.0));
    CHECK(!supremo::ShouldInvokeDirectRequestReviveFallback(true, false, false, false, false, 10.0, 10.24));
    CHECK(supremo::ShouldInvokeDirectRequestReviveFallback(true, false, false, false, false, 10.0, 10.25));
    CHECK(!supremo::ShouldInvokeDirectRequestReviveFallback(true, false, false, false, true, 10.0, 11.0));
    CHECK(supremo::ShouldInvokeDirectRequestReviveFallback(true, false, true, true, false, 10.0, 10.25));

    // 4. ShouldTriggerStuckDownedRecovery
    CHECK(!supremo::ShouldTriggerStuckDownedRecovery(supremo::kLifeState_Downed, true, false, false, 10.0, 0.0, 0, 12.0));
    CHECK(!supremo::ShouldTriggerStuckDownedRecovery(supremo::kLifeState_Alive, false, false, false, 10.0, 0.0, 0, 12.0));
    CHECK(!supremo::ShouldTriggerStuckDownedRecovery(supremo::kLifeState_Alive, true, true, false, 10.0, 0.0, 0, 12.0));
    CHECK(!supremo::ShouldTriggerStuckDownedRecovery(supremo::kLifeState_Alive, true, false, true, 10.0, 0.0, 0, 12.0));
    CHECK(!supremo::ShouldTriggerStuckDownedRecovery(supremo::kLifeState_Alive, true, false, false, 10.0, 0.0, 0, 10.74));
    CHECK(supremo::ShouldTriggerStuckDownedRecovery(supremo::kLifeState_Alive, true, false, false, 10.0, 0.0, 0, 10.75));
    CHECK(!supremo::ShouldTriggerStuckDownedRecovery(supremo::kLifeState_Alive, true, false, false, 10.0, 10.75, 1, 11.49));
    CHECK(supremo::ShouldTriggerStuckDownedRecovery(supremo::kLifeState_Alive, true, false, false, 10.0, 10.75, 1, 11.50));
    CHECK(!supremo::ShouldTriggerStuckDownedRecovery(supremo::kLifeState_Alive, true, false, false, 10.0, 10.75, 4, 20.0));

    // 5. ShouldTriggerClientReplicatedSuper suppresses synchronous SP/Host re-entrancy
    CHECK(!supremo::ShouldTriggerClientReplicatedSuper(true, 1, 1, 10.0, -100.0, true));
    CHECK(supremo::ShouldTriggerClientReplicatedSuper(true, 1, 1, 10.0, -100.0, false));
}

void TestTriadorLaVaritaAmmoPreserve() {
    supremo::ModConfig cfg{}; // defaults enabled (PreserveLaVaritaAmmo = true)

    // 0 reserve -> restore full / remaining Triador magazine
    CHECK(supremo::ComputePreservedLaVaritaAmmo(cfg, true, true, 0, 1, 14, 0, 14) == 14U);
    CHECK(supremo::ComputePreservedLaVaritaAmmo(cfg, true, true, 0, 1, 9,  0, 14) == 9U);

    // Partial reserve (less than remaining Triador clip) -> preserve remaining Triador rounds
    CHECK(supremo::ComputePreservedLaVaritaAmmo(cfg, true, true, 0, 1, 14, 5, 14) == 14U);
    CHECK(supremo::ComputePreservedLaVaritaAmmo(cfg, true, true, 0, 1, 9,  5, 14) == 9U);

    // Full reserve already matched or exceeded remaining Triador clip -> no-op
    CHECK(supremo::ComputePreservedLaVaritaAmmo(cfg, true, true, 0, 1, 14, 14, 14) == 0U);
    CHECK(supremo::ComputePreservedLaVaritaAmmo(cfg, true, true, 0, 1, 9,  14, 14) == 0U);

    // Empty Triador clip -> no-op
    CHECK(supremo::ComputePreservedLaVaritaAmmo(cfg, true, true, 0, 1, 0,  0,  14) == 0U);

    // Clamp above magCapacity
    CHECK(supremo::ComputePreservedLaVaritaAmmo(cfg, true, true, 0, 1, 20, 0,  14) == 14U);
    CHECK(supremo::ComputePreservedLaVaritaAmmo(cfg, true, true, 0, 1, 20, 14, 14) == 0U);

    // Non-local player, non-La-Varita weapon, wrong mode transition -> no-op
    CHECK(supremo::ComputePreservedLaVaritaAmmo(cfg, false, true,  0, 1, 14, 0, 14) == 0U);
    CHECK(supremo::ComputePreservedLaVaritaAmmo(cfg, true,  false, 0, 1, 14, 0, 14) == 0U);
    CHECK(supremo::ComputePreservedLaVaritaAmmo(cfg, true,  true,  1, 1, 14, 0, 14) == 0U);
    CHECK(supremo::ComputePreservedLaVaritaAmmo(cfg, true,  true,  0, 0, 14, 0, 14) == 0U);

    // Config switches honored
    supremo::ModConfig noEnh = cfg;
    noEnh.enableTriadorEnhancement = false;
    CHECK(supremo::ComputePreservedLaVaritaAmmo(noEnh, true, true, 0, 1, 14, 0, 14) == 0U);

    supremo::ModConfig noPreserve = cfg;
    noPreserve.triadorPreserveLaVaritaAmmo = false;
    CHECK(supremo::ComputePreservedLaVaritaAmmo(noPreserve, true, true, 0, 1, 14, 0, 14) == 0U);
}

void TestFishingRodSlotAutoRepair() {
    // Pre-mod vanilla save (only 3 top-row slots populated, cols 3..6 == 0) must reset
    CHECK(supremo::ShouldResetFishingRodModColumn(supremo::kGearGridFishingRod, true, 3, 0ULL, -1));
    CHECK(supremo::ShouldResetFishingRodModColumn(supremo::kGearGridFishingRod, true, 4, 0ULL, 0));
    CHECK(supremo::ShouldResetFishingRodModColumn(supremo::kGearGridFishingRod, true, 6, 0ULL, -1));
    CHECK(!supremo::ShouldResetFishingRodModColumn(supremo::kGearGridFishingRod, true, 0, 0ULL, -1));
    CHECK(!supremo::ShouldResetFishingRodModColumn(supremo::kGearGridFishingRod, true, 2, 0ULL, -1));

    // Legacy rifle ColumnDesc IDs persisted on fishing rod columns 3..6 must reset regardless of choiceIdx
    CHECK(supremo::ShouldResetFishingRodModColumn(supremo::kGearGridFishingRod, true, 3, 9015992000000017ULL, 0));
    CHECK(supremo::ShouldResetFishingRodModColumn(supremo::kGearGridFishingRod, true, 4, 9015992000000002ULL, 5));
    CHECK(supremo::ShouldResetFishingRodModColumn(supremo::kGearGridFishingRod, true, 5, 9015992000000005ULL, -1));
    CHECK(supremo::ShouldResetFishingRodModColumn(supremo::kGearGridFishingRod, true, 6, 9015992000000008ULL, 0));

    // Broken v1.4 fishing rod ColumnDesc IDs with invalid choiceIdx (< 0) must reset
    CHECK(supremo::ShouldResetFishingRodModColumn(supremo::kGearGridFishingRod, true, 3, 9015992920000012ULL, -1));
    CHECK(supremo::ShouldResetFishingRodModColumn(supremo::kGearGridFishingRod, true, 4, 9015992920000015ULL, -1));
    CHECK(supremo::ShouldResetFishingRodModColumn(supremo::kGearGridFishingRod, true, 5, 9015992920000018ULL, -1));
    CHECK(supremo::ShouldResetFishingRodModColumn(supremo::kGearGridFishingRod, true, 6, 9015992920000021ULL, -1));

    // Healthy empty (choiceIdx == 0) or modded (choiceIdx > 0) fishing rod slots MUST NOT reset
    CHECK(!supremo::ShouldResetFishingRodModColumn(supremo::kGearGridFishingRod, true, 3, 9015992920000012ULL, 0));
    CHECK(!supremo::ShouldResetFishingRodModColumn(supremo::kGearGridFishingRod, true, 4, 9015992920000015ULL, 7));
    CHECK(!supremo::ShouldResetFishingRodModColumn(supremo::kGearGridFishingRod, true, 6, 9015992920000021ULL, 20));

    // Wrong grid ID, non-reconcile init, or top-row attachment columns 0..2 MUST NOT reset
    CHECK(!supremo::ShouldResetFishingRodModColumn(9015387384439578ULL, true, 3, 9015992000000017ULL, -1));
    CHECK(!supremo::ShouldResetFishingRodModColumn(supremo::kGearGridFishingRod, false, 3, 9015992000000017ULL, -1));
    CHECK(!supremo::ShouldResetFishingRodModColumn(supremo::kGearGridFishingRod, true, 0, 9015992000000017ULL, -1));
    CHECK(!supremo::ShouldResetFishingRodModColumn(supremo::kGearGridFishingRod, true, 2, 9015992920000012ULL, -1));
}

volatile LONG g_vadStressStop = 0;

DWORD WINAPI VadStressWorker(LPVOID) {
    while (InterlockedCompareExchange(&g_vadStressStop, 0, 0) == 0) {
        void* p = VirtualAlloc(nullptr, 65536, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (p) {
            *static_cast<volatile uint8_t*>(p) = 1;
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return 0;
}

void TestCoopFastPathBenchmark() {
    constexpr int kIters = 20000;
    alignas(64) uint8_t fakeGrid[0xA90]{};
    const uint64_t nonFishGridId = 9015387384439578ULL; // typical firearm GearGrid
    std::memcpy(fakeGrid + 0xA80, &nonFishGridId, sizeof(nonFishGridId));
    const uintptr_t gridAddr = reinterpret_cast<uintptr_t>(fakeGrid);

    LARGE_INTEGER freq{};
    QueryPerformanceFrequency(&freq);
    const double ticksToNs = 1e9 / static_cast<double>(freq.QuadPart);
    const double ticksToMs = 1e3 / static_cast<double>(freq.QuadPart);

    auto runBench = [&](const char* label) {
        volatile uint64_t sink = 0;
        LARGE_INTEGER t0{}, t1{}, t2{};
        QueryPerformanceCounter(&t0);
        for (int i = 0; i < kIters; ++i) {
            uint64_t gid = 0;
            if (hook::SafeRead(gridAddr + 0xA80, gid) && gid == supremo::kGearGridFishingRod) {
                sink = sink + gid;
            }
        }
        QueryPerformanceCounter(&t1);
        for (int i = 0; i < kIters; ++i) {
            if (gridAddr >= 0x10000ULL && gridAddr < 0x00007FFFFFFFFFFFULL && (gridAddr & 0x7ULL) == 0) {
                const uint64_t gid = *reinterpret_cast<const uint64_t*>(gridAddr + 0xA80);
                if (gid == supremo::kGearGridFishingRod) {
                    sink = sink + gid;
                }
            }
        }
        QueryPerformanceCounter(&t2);
        const double oldTicks = static_cast<double>(t1.QuadPart - t0.QuadPart);
        const double newTicks = static_cast<double>(t2.QuadPart - t1.QuadPart);
        const double oldNs = (oldTicks * ticksToNs) / static_cast<double>(kIters);
        const double newNs = (newTicks * ticksToNs) / static_cast<double>(kIters);
        const double oldMs = oldTicks * ticksToMs;
        const double newMs = newTicks * ticksToMs;
        const double speedup = (newTicks > 0.0) ? (oldTicks / newTicks) : 0.0;
        std::printf("  [BENCH] %s (%d calls): v1.2.8(VirtualQuery)=%.1fns/call (%.2fms) vs v1.2.9(FastPath)=%.2fns/call (%.3fms) | speedup=%.1fx (sink=%llu)\n",
            label, kIters, oldNs, oldMs, newNs, newMs, speedup, static_cast<unsigned long long>(sink));
        CHECK(newNs < 50.0);
        CHECK(oldTicks > newTicks * 5.0);
    };

    runBench("SingleThread");

    // 4-thread concurrent VirtualAlloc/VirtualFree simulates co-op streaming + DX12 VAD tree lock contention
    InterlockedExchange(&g_vadStressStop, 0);
    HANDLE threads[4]{};
    for (int i = 0; i < 4; ++i) {
        threads[i] = CreateThread(nullptr, 0, VadStressWorker, nullptr, 0, nullptr);
        CHECK(threads[i] != nullptr);
    }
    Sleep(10);
    runBench("Coop4ThreadVADContention");
    InterlockedExchange(&g_vadStressStop, 1);
    WaitForMultipleObjects(4, threads, TRUE, 5000);
    for (int i = 0; i < 4; ++i) {
        if (threads[i]) CloseHandle(threads[i]);
    }
}

} // namespace

int main() {
    std::printf("=== FC6 Supremo Overhaul Native Unit Tests ===\n");
    TestIniLoadingAndClamping();
    TestSelfRevivePriorityMatrix();
    TestManualCancelAndSalvoStateMachine();
    TestRemappingsKeybindParser();
    TestDeepWaterSelfReviveDecisions();
    TestLifecycleAndHotPathDecisions();
    TestCoopLocalPlayerFilter();
    TestPassiveGadgetDeadlockSelfHeal();
    TestFuriosoMedicParityDecisions();
    TestDownedSoftlockFixDecisions();
    TestTriadorLaVaritaAmmoPreserve();
    TestFishingRodSlotAutoRepair();
    TestCoopFastPathBenchmark();
    TestHookMemorySafety();
    TestCrossBuildSymbolResolverAndRipHook();
    if (g_failures > 0) {
        std::fprintf(stderr, "FAILED %d assertions!\n", g_failures);
        return 1;
    }
    std::printf("ALL UNIT TESTS PASSED!\n");
    return 0;
}

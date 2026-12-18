#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <cassert>
#include <cstring>
#include <string>

#include "config.h"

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
    CHECK(cfg.medicEarlyLaunchOnAnimStart == false);
    CHECK(cfg.medicExterminadorBurstSeconds >= 0.249f && cfg.medicExterminadorBurstSeconds <= 0.251f); // clamped min 0.25
    CHECK(cfg.medicFireExterminadorRockets == false);
    CHECK(cfg.selfDamageImmunitySeconds >= 9.99f && cfg.selfDamageImmunitySeconds <= 10.01f); // clamped max 10.0
    CHECK(cfg.triadorContinuousAreaHeal == false);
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

} // namespace

int main() {
    std::printf("=== FC6 Supremo Overhaul Native Unit Tests ===\n");
    TestIniLoadingAndClamping();
    TestSelfRevivePriorityMatrix();
    TestManualCancelAndSalvoStateMachine();
    TestRemappingsKeybindParser();
    if (g_failures > 0) {
        std::fprintf(stderr, "FAILED %d assertions!\n", g_failures);
        return 1;
    }
    std::printf("ALL UNIT TESTS PASSED!\n");
    return 0;
}

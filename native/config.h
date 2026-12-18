#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdint>
#include <cstdlib>
#include <string>

namespace supremo {

// Vanilla / mod backpack IDs (64-bit DisLib item IDs from rpgbackpackdefinition.ndb)
constexpr uint64_t kBpMedic        = 9015275062337748ULL;
constexpr uint64_t kBpTriada       = 9015327812260798ULL;
constexpr uint64_t kBpGladiador    = 9015327924521410ULL;
constexpr uint64_t kBpVolta        = 9015275064408347ULL;
constexpr uint64_t kBpFurioso      = 9015275065144486ULL;
constexpr uint64_t kBpExterminador = 9015275065495359ULL;
constexpr uint64_t kBpFantasma     = 9015327923950609ULL;

// Special Supremo weapon item IDs (itemdescriptor.ndb)
constexpr uint64_t kWpnArtilleryStrike = 9015341508499630ULL; // Exterminador rockets
constexpr uint64_t kWpnPoisonStrike    = 9015402556686575ULL; // Fantasma poison salvo

// Fatal vs overridable damage/death stim hashes verified in FC_m64d3d12.dll
constexpr uint32_t kHashQte       = 0x3AE8F878U;
constexpr uint32_t kHashDeathZone = 0xE8CCD911U;
constexpr uint32_t kHashFall1     = 0x8EA59B69U;

struct ModConfig {
    // [General]
    int   hotReloadKey                    = 0x7A;   // VK_F11 (avoids peek_jump_drop_aim's F10)
    bool  enableLog                       = true;
    bool  enableManualCancelOnSecondPress = true;
    bool  protectManualCancelDuringAnim   = true;   // shield full release anim & Medic salvo against accidental cancel
    float manualCancelDebounceSeconds     = 0.40f;  // prevent accidental instant cancel on activation press
    int   manualCancelKeyOverride         = 0;      // 0 = auto-detect Supremo key (fallback 0x5A 'Z')
    bool  manualCancelGamepadCombo        = true;   // LB + RB on XInput controller

    // [Medic]
    bool  enableMedicCombo                = true;
    bool  medicEarlyLaunchOnAnimStart     = true;   // start rocket->poison salvo immediately at anim t=0.00s
    float medicExterminadorBurstSeconds   = 1.00f;  // wait full 5 rockets (~1.00s) before equipping Fantasma poison
    bool  medicFireExterminadorRockets    = true;
    bool  medicFireFantasmaPoison         = true;
    bool  medicFireVoltaEmp               = true;
    bool  medicFireFuriosoBlast           = true;
    bool  medicGrantGladiadorOverheal     = true;
    float selfDamageImmunitySeconds       = 3.0f;   // block own 4-pack rockets/poison/firebomb/EMP self-damage (0~3s window)

    // [Triador]
    bool  enableTriadorEnhancement        = true;
    bool  triadorGrantGladiadorOverheal   = true;
    bool  triadorContinuousAreaHeal       = true;   // run Medic 40 HP/s aura during Triador active window

    // [SelfRevive]
    bool  enablePriorityOverride          = true;
    bool  overrideFall                    = true;
    bool  overrideFire                    = true;
    bool  overrideSuicide                 = true;
    bool  overrideVehicle                 = true;
    bool  overrideDrownAndSwim            = true;
    bool  overrideCooldown                = true;
    bool  autoExtinguishFireWhenDowned    = true;
    float downedInvulSeconds              = 3.0f;   // protect downed player against DoT/follow-up hits
    float postReviveInvulSeconds          = 6.0f;   // synced live into CReviveService +0xE0
};

inline float ClampFloat(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

inline int ClampInt(int v, int lo, int hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

inline void SanitizeConfig(ModConfig& cfg) {
    cfg.hotReloadKey = ClampInt(cfg.hotReloadKey, 0x08, 0xFE);
    cfg.manualCancelKeyOverride = ClampInt(cfg.manualCancelKeyOverride, 0, 0xFE);
    cfg.manualCancelDebounceSeconds = ClampFloat(cfg.manualCancelDebounceSeconds, 0.10f, 3.00f);
    cfg.medicExterminadorBurstSeconds = ClampFloat(cfg.medicExterminadorBurstSeconds, 0.25f, 3.00f);
    cfg.selfDamageImmunitySeconds = ClampFloat(cfg.selfDamageImmunitySeconds, 0.0f, 10.00f);
    cfg.downedInvulSeconds = ClampFloat(cfg.downedInvulSeconds, 0.0f, 15.00f);
    cfg.postReviveInvulSeconds = ClampFloat(cfg.postReviveInvulSeconds, 0.0f, 30.00f);
}

inline bool ReadIniBool(const wchar_t* sec, const wchar_t* key, bool defVal, const std::wstring& path) {
    return GetPrivateProfileIntW(sec, key, defVal ? 1 : 0, path.c_str()) != 0;
}

inline int ReadIniIntAutoBase(const wchar_t* sec, const wchar_t* key, int defVal, const std::wstring& path) {
    wchar_t buf[64]{};
    DWORD n = GetPrivateProfileStringW(sec, key, L"", buf, 64, path.c_str());
    if (n == 0) return defVal;
    wchar_t* end = nullptr;
    long v = std::wcstol(buf, &end, 0); // supports 0x7A hex or decimal
    if (end == buf) return defVal;
    return static_cast<int>(v);
}

inline float ReadIniFloat(const wchar_t* sec, const wchar_t* key, float defVal, const std::wstring& path) {
    wchar_t buf[64]{};
    DWORD n = GetPrivateProfileStringW(sec, key, L"", buf, 64, path.c_str());
    if (n == 0) return defVal;
    wchar_t* end = nullptr;
    float v = std::wcstof(buf, &end);
    if (end == buf) return defVal;
    return v;
}

inline ModConfig LoadConfigFromIni(const std::wstring& iniPath) {
    ModConfig cfg{};
    cfg.hotReloadKey = ReadIniIntAutoBase(L"General", L"HotReloadKey", cfg.hotReloadKey, iniPath);
    cfg.enableLog = ReadIniBool(L"General", L"EnableLog", cfg.enableLog, iniPath);
    cfg.enableManualCancelOnSecondPress = ReadIniBool(L"General", L"EnableManualCancelOnSecondPress", cfg.enableManualCancelOnSecondPress, iniPath);
    cfg.protectManualCancelDuringAnim = ReadIniBool(L"General", L"ProtectManualCancelDuringAnim", cfg.protectManualCancelDuringAnim, iniPath);
    cfg.manualCancelDebounceSeconds = ReadIniFloat(L"General", L"ManualCancelDebounceSeconds", cfg.manualCancelDebounceSeconds, iniPath);
    cfg.manualCancelKeyOverride = ReadIniIntAutoBase(L"General", L"ManualCancelKeyOverride", cfg.manualCancelKeyOverride, iniPath);
    cfg.manualCancelGamepadCombo = ReadIniBool(L"General", L"ManualCancelGamepadCombo", cfg.manualCancelGamepadCombo, iniPath);

    cfg.enableMedicCombo = ReadIniBool(L"Medic", L"EnableMedicCombo", cfg.enableMedicCombo, iniPath);
    cfg.medicEarlyLaunchOnAnimStart = ReadIniBool(L"Medic", L"EarlyLaunchOnAnimStart", cfg.medicEarlyLaunchOnAnimStart, iniPath);
    cfg.medicExterminadorBurstSeconds = ReadIniFloat(L"Medic", L"ExterminadorBurstSeconds", cfg.medicExterminadorBurstSeconds, iniPath);
    cfg.medicFireExterminadorRockets = ReadIniBool(L"Medic", L"FireExterminadorRockets", cfg.medicFireExterminadorRockets, iniPath);
    cfg.medicFireFantasmaPoison = ReadIniBool(L"Medic", L"FireFantasmaPoison", cfg.medicFireFantasmaPoison, iniPath);
    cfg.medicFireVoltaEmp = ReadIniBool(L"Medic", L"FireVoltaEmp", cfg.medicFireVoltaEmp, iniPath);
    cfg.medicFireFuriosoBlast = ReadIniBool(L"Medic", L"FireFuriosoBlast", cfg.medicFireFuriosoBlast, iniPath);
    cfg.medicGrantGladiadorOverheal = ReadIniBool(L"Medic", L"GrantGladiadorOverheal", cfg.medicGrantGladiadorOverheal, iniPath);
    cfg.selfDamageImmunitySeconds = ReadIniFloat(L"Medic", L"SelfDamageImmunitySeconds", cfg.selfDamageImmunitySeconds, iniPath);

    cfg.enableTriadorEnhancement = ReadIniBool(L"Triador", L"EnableTriadorEnhancement", cfg.enableTriadorEnhancement, iniPath);
    cfg.triadorGrantGladiadorOverheal = ReadIniBool(L"Triador", L"GrantGladiadorOverheal", cfg.triadorGrantGladiadorOverheal, iniPath);
    cfg.triadorContinuousAreaHeal = ReadIniBool(L"Triador", L"ContinuousAreaHeal", cfg.triadorContinuousAreaHeal, iniPath);

    cfg.enablePriorityOverride = ReadIniBool(L"SelfRevive", L"EnablePriorityOverride", cfg.enablePriorityOverride, iniPath);
    cfg.overrideFall = ReadIniBool(L"SelfRevive", L"OverrideFall", cfg.overrideFall, iniPath);
    cfg.overrideFire = ReadIniBool(L"SelfRevive", L"OverrideFire", cfg.overrideFire, iniPath);
    cfg.overrideSuicide = ReadIniBool(L"SelfRevive", L"OverrideSuicide", cfg.overrideSuicide, iniPath);
    cfg.overrideVehicle = ReadIniBool(L"SelfRevive", L"OverrideVehicle", cfg.overrideVehicle, iniPath);
    cfg.overrideDrownAndSwim = ReadIniBool(L"SelfRevive", L"OverrideDrownAndSwim", cfg.overrideDrownAndSwim, iniPath);
    cfg.overrideCooldown = ReadIniBool(L"SelfRevive", L"OverrideCooldown", cfg.overrideCooldown, iniPath);
    cfg.autoExtinguishFireWhenDowned = ReadIniBool(L"SelfRevive", L"AutoExtinguishFireWhenDowned", cfg.autoExtinguishFireWhenDowned, iniPath);
    cfg.downedInvulSeconds = ReadIniFloat(L"SelfRevive", L"DownedInvulSeconds", cfg.downedInvulSeconds, iniPath);
    cfg.postReviveInvulSeconds = ReadIniFloat(L"SelfRevive", L"PostReviveInvulSeconds", cfg.postReviveInvulSeconds, iniPath);

    SanitizeConfig(cfg);
    return cfg;
}

// ============================================================================
// Pure deterministic decision helpers (shared by runtime & unit tests)
// ============================================================================

enum class ReviveStimCause : uint8_t {
    None = 0,
    QTE,
    DeathZone,
    Fall,
    Fire,
    Suicide,
    Vehicle,
    Swimming,
    Drown,
    Cooldown,
    Disabled,
    Other,
};

inline bool IsAlwaysFatalStimHash(uint32_t stimHash) {
    return stimHash == kHashQte || stimHash == kHashDeathZone;
}

inline ReviveStimCause ClassifyFatalContext(
    uint32_t stimHash,
    uint8_t isSuicide,
    bool inVehicle,
    bool isSwimming,
    bool reviveCooldownActive,
    bool reviveDisabled,
    uint32_t fall2Hash,
    uint32_t fire1Hash,
    uint32_t fire2Hash,
    uint32_t drownHash)
{
    if (stimHash == kHashQte) return ReviveStimCause::QTE;
    if (stimHash == kHashDeathZone) return ReviveStimCause::DeathZone;
    if (inVehicle) return ReviveStimCause::Vehicle;
    if (isSwimming) return ReviveStimCause::Swimming;
    if (reviveCooldownActive) return ReviveStimCause::Cooldown;
    if (reviveDisabled) return ReviveStimCause::Disabled;
    if (stimHash != 0 && (stimHash == fire1Hash || stimHash == fire2Hash)) return ReviveStimCause::Fire;
    if (isSuicide != 0) return ReviveStimCause::Suicide;
    if (stimHash != 0 && stimHash == drownHash) return ReviveStimCause::Drown;
    if (stimHash == kHashFall1 || (stimHash != 0 && stimHash == fall2Hash)) return ReviveStimCause::Fall;
    return ReviveStimCause::Other;
}

inline bool ShouldOverrideReviveForSelfRevive(
    const ModConfig& cfg,
    bool hasSelfReviveFlag,
    bool isSuperReady,
    bool hasPawn,
    bool isAlreadyDead,
    ReviveStimCause cause)
{
    if (!cfg.enablePriorityOverride || !hasSelfReviveFlag || !isSuperReady || !hasPawn || isAlreadyDead) {
        return false;
    }
    switch (cause) {
    case ReviveStimCause::QTE:
    case ReviveStimCause::DeathZone:
        // Strictly preserve scripted/mission QTE deaths and out-of-bounds death zones
        return false;
    case ReviveStimCause::Fall:
        return cfg.overrideFall;
    case ReviveStimCause::Fire:
        return cfg.overrideFire;
    case ReviveStimCause::Suicide:
        return cfg.overrideSuicide;
    case ReviveStimCause::Vehicle:
        return cfg.overrideVehicle;
    case ReviveStimCause::Swimming:
    case ReviveStimCause::Drown:
        return cfg.overrideDrownAndSwim;
    case ReviveStimCause::Cooldown:
    case ReviveStimCause::Disabled:
        return cfg.overrideCooldown;
    case ReviveStimCause::None:
    case ReviveStimCause::Other:
        return true;
    }
    return false;
}

inline double GetSuperAnimProtectionSeconds(uint64_t backpackId, bool isDownedSelfRevive) {
    if (isDownedSelfRevive) return 4.85; // selfrevive_l = 4.8333s
    switch (backpackId) {
    case kBpMedic:        return 3.30; // areaheal = 3.2333s
    case kBpTriada:       return 3.90; // huntervision = 3.8333s
    case kBpGladiador:    return 4.00; // adrenalinesyringe = 3.9667s
    case kBpVolta:        return 3.55; // empshock = 3.5000s
    case kBpFurioso:      return 3.95; // firebomb = 3.9000s
    case kBpExterminador: return 3.05; // artillerystrike = 3.0000s
    case kBpFantasma:     return 4.35; // poisonstrike = 4.3333s
    default:              return 3.50;
    }
}

inline double GetPostActivateAnimFallbackSeconds(uint64_t backpackId) {
    switch (backpackId) {
    case kBpMedic:     return 2.40; // 3.233 - 0.900 + margin
    case kBpTriada:    return 1.30; // 3.833 - 2.600 + margin
    case kBpGladiador: return 2.15; // 3.967 - 1.900 + margin
    case kBpVolta:     return 2.05; // 3.500 - 1.500 + margin
    case kBpFurioso:   return 3.05; // 3.900 - 0.900 + margin
    default:           return 2.20;
    }
}

inline bool ShouldTriggerManualCancel(
    const ModConfig& cfg,
    bool superActive,
    double elapsedSeconds,
    bool keyNowDown,
    bool keyPrevDown,
    bool gamepadComboNow,
    bool gamepadComboPrev,
    bool inAnimOrSalvoProtection = false)
{
    if (!cfg.enableManualCancelOnSecondPress || !superActive) return false;
    if (cfg.protectManualCancelDuringAnim && inAnimOrSalvoProtection) return false;
    if (elapsedSeconds < static_cast<double>(cfg.manualCancelDebounceSeconds)) return false;
    const bool keyEdge = keyNowDown && !keyPrevDown;
    const bool padEdge = cfg.manualCancelGamepadCombo && gamepadComboNow && !gamepadComboPrev;
    return keyEdge || padEdge;
}

enum class MedicSalvoStage : uint8_t {
    Idle = 0,
    EquipExterminador = 1,
    WaitExterminadorWeapon = 2,
    DelayBeforeFantasma = 3,
    EquipFantasma = 4,
    WaitFantasmaWeapon = 5,
};

struct MedicSalvoState {
    MedicSalvoStage stage = MedicSalvoStage::Idle;
    double stageEnterSec = 0.0;
    bool fireExterminador = false;
    bool fireFantasma = false;
};

enum class SalvoAction : uint8_t {
    None = 0,
    CallAddAndEquipExterminador,
    FireArtilleryNow,
    CallAddAndEquipFantasma,
    RestoreBackpackAndFinish,
};

inline SalvoAction AdvanceMedicSalvo(
    MedicSalvoState& st,
    double nowSec,
    bool weaponReady,
    double weaponDelaySec = 1.00,
    double stageTimeoutSec = 1.50)
{
    switch (st.stage) {
    case MedicSalvoStage::Idle:
        return SalvoAction::None;

    case MedicSalvoStage::EquipExterminador:
        if (!st.fireExterminador) {
            st.stage = st.fireFantasma ? MedicSalvoStage::WaitFantasmaWeapon : MedicSalvoStage::Idle;
            st.stageEnterSec = nowSec;
            return st.fireFantasma ? SalvoAction::CallAddAndEquipFantasma : SalvoAction::None;
        }
        st.stage = MedicSalvoStage::WaitExterminadorWeapon;
        st.stageEnterSec = nowSec;
        return SalvoAction::CallAddAndEquipExterminador;

    case MedicSalvoStage::WaitExterminadorWeapon:
        if (weaponReady) {
            st.stage = st.fireFantasma ? MedicSalvoStage::DelayBeforeFantasma : MedicSalvoStage::Idle;
            st.stageEnterSec = nowSec;
            return SalvoAction::FireArtilleryNow;
        }
        if ((nowSec - st.stageEnterSec) >= stageTimeoutSec) {
            st.stage = st.fireFantasma ? MedicSalvoStage::WaitFantasmaWeapon : MedicSalvoStage::Idle;
            st.stageEnterSec = nowSec;
            return st.fireFantasma ? SalvoAction::CallAddAndEquipFantasma : SalvoAction::RestoreBackpackAndFinish;
        }
        return SalvoAction::None;

    case MedicSalvoStage::DelayBeforeFantasma:
        if ((nowSec - st.stageEnterSec) >= weaponDelaySec) {
            st.stage = MedicSalvoStage::WaitFantasmaWeapon;
            st.stageEnterSec = nowSec;
            return SalvoAction::CallAddAndEquipFantasma;
        }
        return SalvoAction::None;

    case MedicSalvoStage::EquipFantasma:
        if (!st.fireFantasma) {
            st.stage = MedicSalvoStage::Idle;
            return SalvoAction::RestoreBackpackAndFinish;
        }
        st.stage = MedicSalvoStage::WaitFantasmaWeapon;
        st.stageEnterSec = nowSec;
        return SalvoAction::CallAddAndEquipFantasma;

    case MedicSalvoStage::WaitFantasmaWeapon:
        if (weaponReady) {
            st.stage = MedicSalvoStage::Idle;
            return SalvoAction::FireArtilleryNow;
        }
        if ((nowSec - st.stageEnterSec) >= stageTimeoutSec) {
            st.stage = MedicSalvoStage::Idle;
            return SalvoAction::RestoreBackpackAndFinish;
        }
        return SalvoAction::None;
    }
    return SalvoAction::None;
}

inline int ParseFc6KeyNameToVk(const std::string& token) {
    if (token.empty()) return 0;
    if (token.rfind("KB_", 0) == 0) {
        const std::string k = token.substr(3);
        if (k.size() == 1) {
            const unsigned char c = static_cast<unsigned char>(k[0]);
            if (c >= 'A' && c <= 'Z') return static_cast<int>(c);
            if (c >= 'a' && c <= 'z') return static_cast<int>(c - 'a' + 'A');
            if (c >= '0' && c <= '9') return static_cast<int>(c);
        }
        if (k.size() >= 2 && k.size() <= 3 && (k[0] == 'F' || k[0] == 'f')) {
            char* end = nullptr;
            long fNum = std::strtol(k.c_str() + 1, &end, 10);
            if (end && *end == '\0' && fNum >= 1 && fNum <= 12) {
                return VK_F1 + static_cast<int>(fNum - 1);
            }
        }
        if (k == "LALT") return VK_LMENU;
        if (k == "RALT") return VK_RMENU;
        if (k == "LCTRL") return VK_LCONTROL;
        if (k == "RCTRL") return VK_RCONTROL;
        if (k == "LSHIFT") return VK_LSHIFT;
        if (k == "RSHIFT") return VK_RSHIFT;
        if (k == "SPACE") return VK_SPACE;
        if (k == "TAB") return VK_TAB;
        if (k == "CAPSLOCK") return VK_CAPITAL;
        if (k == "TILDE") return VK_OEM_3;
        if (k == "PAGEUP") return VK_PRIOR;
        if (k == "PAGEDOWN") return VK_NEXT;
        if (k == "HOME") return VK_HOME;
        if (k == "END") return VK_END;
        if (k == "INSERT") return VK_INSERT;
        if (k == "DELETE") return VK_DELETE;
        return 0;
    }
    if (token == "CONTROL_MIDDLE_MOUSE_BUTTON") return VK_MBUTTON;
    if (token == "CONTROL_MOUSE_BUTTON_4") return VK_XBUTTON1;
    if (token == "CONTROL_MOUSE_BUTTON_5") return VK_XBUTTON2;
    return 0;
}

inline int LoadSupremoVkFromRemappingsXml(const std::wstring& xmlPath) {
    if (xmlPath.empty()) return 0;
    FILE* f = _wfopen(xmlPath.c_str(), L"rb");
    if (!f) return 0;
    std::string content;
    char buf[1024]{};
    size_t n = 0;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) {
        content.append(buf, n);
        if (content.size() > 262144) break;
    }
    std::fclose(f);

    const std::string needle = "REMAPPABLE_CONTROL_PLAYER_SUPER";
    const size_t pos = content.find(needle);
    if (pos == std::string::npos) return 0;

    size_t lineStart = content.rfind('<', pos);
    if (lineStart == std::string::npos) lineStart = pos;
    size_t lineEnd = content.find('>', pos);
    if (lineEnd == std::string::npos) lineEnd = content.size();
    const std::string tag = content.substr(lineStart, lineEnd - lineStart + 1);

    auto extractAttr = [&](const char* attr) -> std::string {
        const std::string key = std::string(attr) + "=\"";
        const size_t aPos = tag.find(key);
        if (aPos == std::string::npos) return "";
        const size_t valStart = aPos + key.size();
        const size_t valEnd = tag.find('"', valStart);
        if (valEnd == std::string::npos) return "";
        return tag.substr(valStart, valEnd - valStart);
    };

    int vk = ParseFc6KeyNameToVk(extractAttr("kbm"));
    if (vk == 0) {
        vk = ParseFc6KeyNameToVk(extractAttr("kbm_alt"));
    }
    return vk;
}

} // namespace supremo

// ============================================================================
// Far Cry 6 - Supremo Overhaul Native (fc6_supremo_overhaul.dll)
//
// Incremental Native Layer designed to complement SupremoOverhaul_Base.a3:
//   1. Medic Active Combo: keeps 30s AreaHeal + 30s Composite Buff, and fires
//      Exterminador homing rockets + Fantasma poison salvo + Volta EMP +
//      Furioso firebomb blast ring + Gladiador +200 overcharge heal
//      (with self-damage immunity window; NEVER activates Triador filter).
//   2. Triador Enhanced Utility: keeps 30s Truesight + La Varita wall-pierce +
//      30s Composite Buff, and adds Gladiador +200 overheal + 30s Medic
//      AreaHeal (40 HP/s + fire extinguish), WITHOUT firing the 4 offensive supers.
//   3. Refresh-Only Duration + Manual Cancel on Second Super Press (with debounce,
//      keyboard auto-learn / Z fallback / INI override, and gamepad LB+RB).
//   4. Highest-Priority Self-Revive Override + 3s Downed Invulnerability +
//      Auto-Extinguish Fire + INI-synced PostReviveInvulSeconds (6.0s default).
//      Strictly preserves fatal QTE (0x3AE8F878) & Out-of-Bounds DeathZone (0xE8CCD911).
//   5. F11 Hot-Reload for fc6_supremo_overhaul.ini.
// ============================================================================

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

#include "hook_engine.h"
#include "config.h"

extern "C" {
__declspec(dllexport) const char* NAME        = "FC6 Supremo Overhaul Native";
__declspec(dllexport) const char* DESCRIPTION = "Supremo Overhaul native DLL for Far Cry 6 (Medic 4-Pack Combo, Triador Overheal/Heal, Refresh+Manual Cancel, Priority Self-Revive).";
}

namespace {

// ============================================================================
// Verified FC_m64d3d12.dll RVAs & Byte Signatures (100% matched by verify_native_binary.js)
// ============================================================================

constexpr uintptr_t kRva_StartSuper        = 0x24e04f0;
constexpr uintptr_t kRva_TryStartSuper     = 0x24e0470;
constexpr uintptr_t kRva_OnEnterSupremoState = 0x29dcfe0;
constexpr uintptr_t kRva_BP_Update         = 0x2580d20;
constexpr uintptr_t kRva_CanWaitForRevive  = 0x1bb7460;
constexpr uintptr_t kRva_ManageDeathOrDown = 0x171abd0;
constexpr uintptr_t kRva_HandleDamageStim  = 0x1708570;

constexpr uintptr_t kRva_Global_InvalidDbRef     = 0x6b5f648;
constexpr uintptr_t kRva_Global_InvalidEntHandle = 0x6842228;

// Global hash locations in .xcode (read dynamically at runtime)
constexpr uintptr_t kRva_Global_Fall2 = 0x68652b0;
constexpr uintptr_t kRva_Global_Fire1 = 0x6865518;
constexpr uintptr_t kRva_Global_Fire2 = 0x6865514;
constexpr uintptr_t kRva_Global_Drown = 0x68654dc;

// Engine helpers
constexpr uintptr_t kRva_StopSuper                = 0x24ef9a0;
constexpr uintptr_t kRva_ISuperAbility_Factory    = 0x25d6a00;
constexpr uintptr_t kRva_HasBonusFlag             = 0x197e640;
constexpr uintptr_t kRva_IsSuperReadyForSelfRevive= 0x2538320;
constexpr uintptr_t kRva_GetBackpackWeapon        = 0x2522020;
constexpr uintptr_t kRva_GetAbilityRadius         = 0x2521f70;
constexpr uintptr_t kRva_GetInventoryFromBackpack = 0x133e570;
constexpr uintptr_t kRva_GetPawn                  = 0x12849e0;
constexpr uintptr_t kRva_GetCounters              = 0x133e280;
constexpr uintptr_t kRva_GetPawnVehicle           = 0x26a3b20;
constexpr uintptr_t kRva_IsPawnSwimming           = 0x23ced90;
constexpr uintptr_t kRva_DbRefLookup              = 0x17c7d50;
constexpr uintptr_t kRva_GetWpnCompFast           = 0x148a750;
constexpr uintptr_t kRva_GetWpnCompType           = 0x14cdd60;
constexpr uintptr_t kRva_GetEntityCompSlow        = 0xfdca40;
constexpr uintptr_t kRva_GetMagCapacity           = 0x27d0530;
constexpr uintptr_t kRva_SetAmmoInClip            = 0x282c260;
constexpr uintptr_t kRva_CastArtilleryStrat       = 0x2589860;
constexpr uintptr_t kRva_CollectArtilleryTargets  = 0x27babd0;
constexpr uintptr_t kRva_SetArtilleryTargets      = 0x282ca70;
constexpr uintptr_t kRva_FreeTargetVec            = 0x9ee370;
constexpr uintptr_t kRva_GetWeaponHolder          = 0x2306700;
constexpr uintptr_t kRva_PoolUpdate               = 0x27edb20;
constexpr uintptr_t kRva_Mortar_v48               = 0x2852bd0;
constexpr uintptr_t kRva_Mortar_v50               = 0x27b6360;

// Concrete ISuperAbility handlers
constexpr uintptr_t kRva_Adrenaline_v12 = 0x25d43f0;
constexpr uintptr_t kRva_Base_v10       = 0x25a2380;
constexpr uintptr_t kRva_EMP_v9         = 0x259c8c0;
constexpr uintptr_t kRva_EMP_v12        = 0x25d4840;
constexpr uintptr_t kRva_EMP_v13        = 0x25d5ed0;
constexpr uintptr_t kRva_EMP_v4         = 0x25f5a10;
constexpr uintptr_t kRva_Firebomb_v12   = 0x25d4fa0;
constexpr uintptr_t kRva_Firebomb_v13   = 0x25d5ef0;
constexpr uintptr_t kRva_Firebomb_v4    = 0x25f5c80;
constexpr uintptr_t kRva_Artillery_v12  = 0x25d44b0;
constexpr uintptr_t kRva_Medic_v12      = 0x25d59d0;
constexpr uintptr_t kRva_Medic_v13      = 0x25d5f00;
constexpr uintptr_t kRva_Medic_v4       = 0x25f5e70;

// Verified byte signatures (used by hook verification & verify_native_binary.js)
const uint8_t kPrologue_StartSuper[17] = {
    0x48, 0x89, 0x5C, 0x24, 0x10, 0x57, 0x48, 0x83,
    0xEC, 0x20, 0x48, 0x8B, 0x05, 0x47, 0xF1, 0x67,
    0x04
};
const uint8_t kPrologue_TryStartSuper[16] = {
    0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B,
    0x05, 0xCB, 0xF1, 0x67, 0x04, 0x48, 0x8B, 0xD9
};
const uint8_t kPrologue_BP_Update[15] = {
    0x4C, 0x8B, 0xDC, 0x53, 0x55, 0x57, 0x41, 0x56,
    0x48, 0x81, 0xEC, 0xA8, 0x00, 0x00, 0x00
};
const uint8_t kPrologue_CanWaitForRevive[20] = {
    0x48, 0x89, 0x5C, 0x24, 0x18, 0x55, 0x56, 0x57,
    0x41, 0x56, 0x41, 0x57, 0x48, 0x8D, 0xAC, 0x24,
    0x10, 0xF5, 0xFF, 0xFF
};
const uint8_t kPrologue_ManageDeathOrDown[18] = {
    0x4C, 0x8B, 0xDC, 0x55, 0x49, 0x8D, 0xAB, 0x88,
    0xFB, 0xFF, 0xFF, 0x48, 0x81, 0xEC, 0x70, 0x05,
    0x00, 0x00
};
const uint8_t kPrologue_HandleDamageStim[16] = {
    0x40, 0x53, 0x55, 0x56, 0x57, 0x48, 0x83, 0xEC,
    0x58, 0x48, 0x8B, 0x41, 0x08, 0x48, 0x8B, 0xD9
};
const uint8_t kPrologue_OnEnterSupremoState[19] = {
    0x48, 0x89, 0x5C, 0x24, 0x18, 0x55, 0x56, 0x57,
    0x41, 0x56, 0x41, 0x57, 0x48, 0x81, 0xEC, 0x80,
    0x00, 0x00, 0x00
};

// Helper entry 12-byte signatures
const uint8_t kSig_StopSuper[12]                 = { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x80, 0xB9, 0xF0, 0x00, 0x00, 0x00 };
const uint8_t kSig_ISuperAbility_Factory[12]     = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B };
const uint8_t kSig_HasBonusFlag[12]              = { 0x48, 0x83, 0xEC, 0x78, 0x0F, 0x29, 0x74, 0x24, 0x60, 0x48, 0x8B, 0x05 };
const uint8_t kSig_IsSuperReadyForSelfRevive[12] = { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0x01, 0x48, 0x83, 0x78 };
const uint8_t kSig_GetBackpackWeapon[12]         = { 0x48, 0x89, 0x5C, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B };
const uint8_t kSig_GetAbilityRadius[12]          = { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B, 0x05, 0xCB, 0xD6, 0x63 };
const uint8_t kSig_DbRefLookup[12]               = { 0x40, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0x41, 0x08, 0x48, 0x8B };
const uint8_t kSig_GetWpnCompFast[12]            = { 0x4C, 0x0F, 0xBF, 0x41, 0x46, 0x48, 0x8B, 0x02, 0x4A, 0x8B, 0x04, 0xC0 };
const uint8_t kSig_GetWpnCompType[12]            = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B };
const uint8_t kSig_GetEntityCompSlow[12]         = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x48, 0x89 };
const uint8_t kSig_GetMagCapacity[12]            = { 0x4C, 0x8B, 0xDC, 0x49, 0x89, 0x5B, 0x20, 0x55, 0x48, 0x81, 0xEC, 0x90 };
const uint8_t kSig_SetAmmoInClip[12]             = { 0x40, 0x53, 0x56, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x8B, 0xFA, 0x48, 0x8B };
const uint8_t kSig_CastArtilleryStrat[12]        = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B };
const uint8_t kSig_CollectArtilleryTargets[12]   = { 0x4C, 0x8B, 0xDC, 0x55, 0x53, 0x56, 0x57, 0x41, 0x55, 0x41, 0x56, 0x41 };
const uint8_t kSig_SetArtilleryTargets[12]       = { 0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48 };
const uint8_t kSig_FreeTargetVec[12]             = { 0x48, 0x83, 0xEC, 0x58, 0x48, 0x8D, 0x41, 0x08, 0x48, 0x89, 0x4C, 0x24 };
const uint8_t kSig_GetWeaponHolder[12]           = { 0x48, 0x89, 0x5C, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8D };
const uint8_t kSig_PoolUpdate[12]                = { 0x4C, 0x8B, 0xDC, 0x55, 0x41, 0x55, 0x41, 0x57, 0x49, 0x8D, 0x6B, 0xA1 };
const uint8_t kSig_Mortar_v48[12]                = { 0x48, 0x89, 0x5C, 0x24, 0x20, 0x56, 0x48, 0x83, 0xEC, 0x60, 0x0F, 0x29 };
const uint8_t kSig_Mortar_v50[12]                = { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0x48, 0x8B, 0x49 };
const uint8_t kSig_GetPawn[12]                   = { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0x01, 0x48, 0x8B, 0x58 };
const uint8_t kSig_GetCounters[12]               = { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0x01, 0x48, 0x8B, 0x58 };
const uint8_t kSig_Adrenaline_v12[12]            = { 0x48, 0x85, 0xD2, 0x0F, 0x84, 0xA9, 0x00, 0x00, 0x00, 0x48, 0x81, 0xEC };
const uint8_t kSig_Base_v10[12]                  = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B };
const uint8_t kSig_EMP_v9[12]                    = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48 };
const uint8_t kSig_EMP_v12[12]                   = { 0x48, 0x85, 0xD2, 0x0F, 0x84, 0x56, 0x07, 0x00, 0x00, 0x4C, 0x8B, 0xDC };
const uint8_t kSig_EMP_v13[12]                   = { 0x48, 0x81, 0xC1, 0x98, 0x00, 0x00, 0x00, 0xBA, 0x0A, 0x00, 0x00, 0x00 };
const uint8_t kSig_EMP_v4[12]                    = { 0x4D, 0x85, 0xC0, 0x0F, 0x84, 0x5C, 0x02, 0x00, 0x00, 0x4C, 0x8B, 0xDC };
const uint8_t kSig_Firebomb_v12[12]              = { 0x48, 0x85, 0xD2, 0x0F, 0x84, 0x6F, 0x06, 0x00, 0x00, 0x4C, 0x8B, 0xDC };
const uint8_t kSig_Firebomb_v13[12]              = { 0x48, 0x81, 0xC1, 0x98, 0x00, 0x00, 0x00, 0xE9, 0x64, 0x8D, 0xFA, 0xFF };
const uint8_t kSig_Firebomb_v4[12]               = { 0x40, 0x55, 0x53, 0x57, 0x48, 0x8D, 0x6C, 0x24, 0xB9, 0x48, 0x81, 0xEC };
const uint8_t kSig_Artillery_v12[12]             = { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8D, 0x4A, 0x08, 0x48, 0x8B };
const uint8_t kSig_Medic_v12[12]                 = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x50, 0x48, 0x8B };
const uint8_t kSig_Medic_v13[12]                 = { 0x48, 0x83, 0xEC, 0x68, 0x48, 0x8D, 0x4A, 0x08, 0xE8, 0xF3, 0xF2, 0xE8 };
const uint8_t kSig_Medic_v4[12]                  = { 0x4C, 0x8B, 0xDC, 0x55, 0x53, 0x57, 0x41, 0x55, 0x49, 0x8D, 0xAB, 0xF8 };

// Struct offsets verified in FC_m64d3d12.dll
constexpr uintptr_t kOff_Bp_EntityWrapper       = 0x08;
constexpr uintptr_t kOff_Bp_DbRef               = 0xD8;
constexpr uintptr_t kOff_Bp_DbRefCached         = 0xE0; // CDbObjectRef cached DB ptr (1 = uncached sentinel)
constexpr uintptr_t kOff_Bp_ReadyTime           = 0xEC;
constexpr uintptr_t kOff_Bp_SuperActive         = 0xF0;
constexpr uintptr_t kOff_Bp_SuperHandlerAbility = 0x138; // SuperHandler (+0x130)->pAbility (+0x08)

constexpr uintptr_t kOff_Emp_PendingWavePtr      = 0xA8; // cleared to 0 by EMP completion callback 0x2599660
constexpr uintptr_t kOff_Firebomb_PendingWavePtr = 0xA0; // cleared to 0 by Firebomb completion callback 0x25997b0

struct ScopedBackpackDbRefSwap {
    uintptr_t bpComp     = 0;
    uint64_t  origId     = 0;
    uintptr_t origCached = 0;
    bool      active     = false;

    ScopedBackpackDbRefSwap(uintptr_t bp, uint64_t newId) : bpComp(bp) {
        if (!bpComp) return;
        if (!hook::SafeRead(bpComp + kOff_Bp_DbRef, origId)) return;
        if (!hook::SafeRead(bpComp + kOff_Bp_DbRefCached, origCached)) return;
        hook::SafeWrite<uint64_t>(bpComp + kOff_Bp_DbRef, newId);
        // Must reset cached DB pointer (+0xE0) to sentinel `1`, otherwise DbRefLookup (0x17c7d50)
        // returns the stale cached backpack DB record instead of resolving `newId`.
        hook::SafeWrite<uintptr_t>(bpComp + kOff_Bp_DbRefCached, 1ULL);
        active = true;
    }

    ~ScopedBackpackDbRefSwap() {
        if (active) {
            hook::SafeWrite<uint64_t>(bpComp + kOff_Bp_DbRef, origId);
            hook::SafeWrite<uintptr_t>(bpComp + kOff_Bp_DbRefCached, origCached);
        }
    }
};

constexpr uint32_t kBonusAttr_AllowSelfRevive = 0x1AD; // FLAG_AllowSelfRevive (429)

struct SuperHandlerStub {
    uintptr_t bpComp;
    uintptr_t pAbility;
};

struct DuniaVec16 {
    uintptr_t data = 0;
    uint64_t  countCap = 0;
};

// ============================================================================
// Engine Function Pointer Typedefs
// ============================================================================

using PFN_StartSuper         = void(__fastcall*)(uintptr_t bpComp);
using PFN_TryStartSuper      = void(__fastcall*)(uintptr_t bpComp);
using PFN_OnEnterSupremoState = void(__fastcall*)(uintptr_t stateObj, uintptr_t playerEntity);
using PFN_BackpackUpdate     = void(__fastcall*)(uintptr_t bpComp, float dt);
using PFN_StopSuper          = void(__fastcall*)(uintptr_t bpComp);
using PFN_CanWaitForRevive   = bool(__fastcall*)(uintptr_t reviveSvc, const uintptr_t* targetHandle, uint8_t isSuicide, const uintptr_t* stimInfo);
using PFN_ManageDeathOrDown  = void(__fastcall*)(uintptr_t countersComp, uintptr_t stimInfo, uint64_t a3, uint64_t a4);
using PFN_HandleDamageStim   = float(__fastcall*)(uintptr_t countersComp, uintptr_t stimInfo, uint8_t bBypassInvul, float a4);

using PFN_Factory                = void(__fastcall*)(SuperHandlerStub* stub);
using PFN_HasBonusFlag           = bool(__fastcall*)(uintptr_t bonusOwner, uint32_t attrId);
using PFN_IsSuperReady           = bool(__fastcall*)(const uintptr_t* targetHandle);
using PFN_GetBackpackWeapon      = void*(__fastcall*)(uintptr_t bpComp, uint64_t* outHandle);
using PFN_GetAbilityRadius       = float(__fastcall*)(uintptr_t bpComp);
using PFN_GetInventoryFromBp     = uintptr_t(__fastcall*)(uintptr_t bpComp);
using PFN_GetPawn                = uintptr_t(__fastcall*)(const uintptr_t* targetHandle);
using PFN_GetCounters            = uintptr_t(__fastcall*)(const uintptr_t* targetHandle);
using PFN_GetPawnVehicle         = uintptr_t(__fastcall*)(uintptr_t pawn);
using PFN_IsPawnSwimming         = uint8_t(__fastcall*)(uintptr_t pawn);
using PFN_DbRefLookup            = uintptr_t(__fastcall*)(uintptr_t dbRef);
using PFN_GetWpnCompFast         = uintptr_t(__fastcall*)(uintptr_t fastTbl, uintptr_t handlePtr, uint8_t zeroFlag);
using PFN_GetWpnCompType         = uintptr_t(__fastcall*)();
using PFN_GetEntityCompSlow      = uintptr_t(__fastcall*)(uintptr_t ent, const uint32_t* typeIdPtr);
using PFN_GetMagCapacity         = uint32_t(__fastcall*)(uintptr_t wpnComp, int32_t fireMode);
using PFN_SetAmmoInClip          = void(__fastcall*)(uintptr_t wpnComp, uint32_t count);
using PFN_CastArtilleryStrat     = uintptr_t(__fastcall*)(uintptr_t fireStrat);
using PFN_CollectArtilleryTargets = void(__fastcall*)(uintptr_t artStrat, uintptr_t ownerHandlePtr, DuniaVec16* outVec);
using PFN_SetArtilleryTargets    = void(__fastcall*)(uintptr_t artStrat, const float* aimPos, const DuniaVec16* targetVec);
using PFN_FreeTargetVec          = void(__fastcall*)(DuniaVec16* vec);
using PFN_GetWeaponHolder        = uintptr_t(__fastcall*)(uintptr_t wpnComp);
using PFN_PoolUpdate             = void(__fastcall*)(uintptr_t poolPtr);
using PFN_MortarUpdate           = void(__fastcall*)(uintptr_t artStrat, float dt, uint32_t phase);
using PFN_MortarInit             = void(__fastcall*)(uintptr_t artStrat);

using PFN_AbilityActivate    = void(__fastcall*)(uintptr_t ability, uintptr_t bpComp);
using PFN_AbilityUpdate      = void(__fastcall*)(uintptr_t ability, float dt, uintptr_t bpComp);
using PFN_AbilityDtor        = void(__fastcall*)(uintptr_t ability, uint32_t flags);

// XInput dynamic definitions (zero XInput DLL import requirement)
struct XInputGamepad {
    uint16_t wButtons;
    uint8_t  bLeftTrigger;
    uint8_t  bRightTrigger;
    int16_t  sThumbLX;
    int16_t  sThumbLY;
    int16_t  sThumbRX;
    int16_t  sThumbRY;
};
struct XInputState {
    uint32_t      dwPacketNumber;
    XInputGamepad Gamepad;
};
using PFN_XInputGetState = DWORD(WINAPI*)(DWORD dwUserIndex, XInputState* pState);

// ============================================================================
// Global State
// ============================================================================

HMODULE          g_selfModule   = nullptr;
uintptr_t        g_gameBase     = 0;
std::wstring     g_moduleDir;
std::wstring     g_iniPath;
std::wstring     g_logPath;
std::mutex       g_logMutex;
std::atomic<bool>g_shuttingDown{false};
std::atomic<bool>g_hooksInstalled{false};

supremo::ModConfig g_cfg{};

// Trampolines to originals
PFN_StartSuper          g_origStartSuper          = nullptr;
PFN_TryStartSuper       g_origTryStartSuper       = nullptr;
PFN_OnEnterSupremoState g_origOnEnterSupremoState = nullptr;
PFN_BackpackUpdate      g_origBackpackUpdate      = nullptr;
PFN_CanWaitForRevive    g_origCanWaitForRevive    = nullptr;
PFN_ManageDeathOrDown   g_origManageDeathOrDown   = nullptr;
PFN_HandleDamageStim    g_origHandleDamageStim    = nullptr;

// Resolved engine helpers
PFN_StopSuper          g_fnStopSuper          = nullptr;
PFN_Factory            g_fnFactory            = nullptr;
PFN_HasBonusFlag       g_fnHasBonusFlag       = nullptr;
PFN_IsSuperReady       g_fnIsSuperReady       = nullptr;
PFN_GetBackpackWeapon  g_fnGetBackpackWeapon  = nullptr;
PFN_GetAbilityRadius   g_fnGetAbilityRadius   = nullptr;
PFN_GetInventoryFromBp g_fnGetInventory       = nullptr;
PFN_GetPawn            g_fnGetPawn            = nullptr;
PFN_GetCounters        g_fnGetCounters        = nullptr;
PFN_GetPawnVehicle     g_fnGetPawnVehicle     = nullptr;
PFN_IsPawnSwimming     g_fnIsPawnSwimming     = nullptr;
PFN_DbRefLookup            g_fnDbRefLookup            = nullptr;
PFN_GetWpnCompFast         g_fnGetWpnCompFast         = nullptr;
PFN_GetWpnCompType         g_fnGetWpnCompType         = nullptr;
PFN_GetEntityCompSlow      g_fnGetEntityCompSlow      = nullptr;
PFN_GetMagCapacity         g_fnGetMagCapacity         = nullptr;
PFN_SetAmmoInClip          g_fnSetAmmoInClip          = nullptr;
PFN_CastArtilleryStrat     g_fnCastArtilleryStrat     = nullptr;
PFN_CollectArtilleryTargets g_fnCollectArtilleryTargets = nullptr;
PFN_SetArtilleryTargets    g_fnSetArtilleryTargets    = nullptr;
PFN_FreeTargetVec          g_fnFreeTargetVec          = nullptr;
PFN_GetWeaponHolder        g_fnGetWeaponHolder        = nullptr;
PFN_PoolUpdate             g_fnPoolUpdate             = nullptr;
PFN_MortarUpdate           g_fnMortarUpdate           = nullptr;
PFN_MortarInit             g_fnMortarInit             = nullptr;
PFN_AbilityActivate    g_fnAdrenalineActivate = nullptr;
PFN_AbilityActivate    g_fnBaseVfxStop        = nullptr;
PFN_AbilityActivate    g_fnEmpVfxStart        = nullptr;
PFN_AbilityActivate    g_fnEmpActivate        = nullptr;
PFN_AbilityActivate    g_fnEmpDeactivate      = nullptr;
PFN_AbilityUpdate      g_fnEmpUpdate          = nullptr;
PFN_AbilityActivate    g_fnFirebombActivate   = nullptr;
PFN_AbilityActivate    g_fnFirebombDeactivate = nullptr;
PFN_AbilityUpdate      g_fnFirebombUpdate     = nullptr;
PFN_AbilityActivate    g_fnArtilleryActivate  = nullptr;
PFN_AbilityActivate    g_fnMedicActivate      = nullptr;
PFN_AbilityActivate    g_fnMedicDeactivate    = nullptr;
PFN_AbilityUpdate      g_fnMedicUpdate        = nullptr;

PFN_XInputGetState     g_fnXInputGetState     = nullptr;
bool                   g_xinputSearched       = false;

hook::HookEntry g_hkStartSuper{};
hook::HookEntry g_hkTryStartSuper{};
hook::HookEntry g_hkOnEnterSupremoState{};
hook::HookEntry g_hkBackpackUpdate{};
hook::HookEntry g_hkCanWaitForRevive{};
hook::HookEntry g_hkManageDeathOrDown{};
hook::HookEntry g_hkHandleDamageStim{};

// Live gameplay tracking
uintptr_t g_activeBpComp             = 0;
uintptr_t g_reviveService            = 0;
uintptr_t g_playerCounters           = 0;
uintptr_t g_triadorMedicAbility      = 0;
uintptr_t g_medicEmpAbility          = 0;
uintptr_t g_medicFirebombAbility     = 0;
double    g_medicAuxUntilSec         = 0.0;
double    g_tempWpnCleanupAtSec      = 0.0;
bool      g_addedTempExtWpn          = false;
bool      g_addedTempFanWpn          = false;
bool      g_prevSuperActive          = false;
bool      g_prevHotReloadDown        = false;
bool      g_prevCancelKeyDown        = false;
bool      g_prevGamepadComboDown     = false;
int       g_remappedSuperVk          = 0;
int       g_detectedSuperVk          = 0;
uint32_t  g_cancelTriggerGuard       = 0;

double g_qpcFreqInv                  = 0.0;
double g_superStartSec               = 0.0;
double g_earlySalvoArmedSec          = -100.0;
double    g_nextEmpPulseSec             = 0.0;
double    g_empPulseEndSec              = 0.0;
uintptr_t g_wpnEntBeforeEquip           = 0;
double    g_wpnFirstSeenSec             = 0.0;
uintptr_t g_calledMortarInitForStrat    = 0;
uintptr_t g_activeArtWpnEnt             = 0;
uintptr_t g_activeArtStrat              = 0;
bool      g_activeArtIsExt              = false;
float     g_lastBurstTimer              = -1.0f;
double    g_burstStartedSec             = 0.0;
uint32_t  g_burstDriveCount             = 0;
double g_selfDamageImmuneUntilSec       = 0.0;
double g_downedInvulUntilSec         = 0.0;
double g_animProtectUntilSec         = 0.0;

supremo::MedicSalvoState g_medicSalvo{};

// ============================================================================
// Logging & Timing Helpers
// ============================================================================

double NowSeconds() {
    if (g_qpcFreqInv == 0.0) {
        LARGE_INTEGER freq{};
        QueryPerformanceFrequency(&freq);
        g_qpcFreqInv = (freq.QuadPart > 0) ? (1.0 / static_cast<double>(freq.QuadPart)) : 0.0;
    }
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    return static_cast<double>(now.QuadPart) * g_qpcFreqInv;
}

void LogLine(const char* fmt, ...) {
    if (!g_cfg.enableLog || g_logPath.empty()) return;
    std::lock_guard<std::mutex> lk(g_logMutex);

    SYSTEMTIME st{};
    GetLocalTime(&st);

    char msgBuf[1024]{};
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(msgBuf, sizeof(msgBuf), fmt, args);
    va_end(args);

    FILE* f = _wfopen(g_logPath.c_str(), L"a");
    if (!f) return;
    std::fprintf(f, "[%02u:%02u:%02u.%03u] %s\n",
        st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, msgBuf);
    std::fclose(f);
}

void InitPaths() {
    wchar_t pathBuf[MAX_PATH]{};
    DWORD n = GetModuleFileNameW(g_selfModule, pathBuf, MAX_PATH);
    std::wstring full(pathBuf, n);
    size_t slash = full.find_last_of(L"\\/");
    g_moduleDir = (slash == std::wstring::npos) ? L"." : full.substr(0, slash);
    g_iniPath = g_moduleDir + L"\\fc6_supremo_overhaul.ini";
    g_logPath = g_moduleDir + L"\\fc6_supremo_overhaul.log";
}

bool IsGameWindowForeground() {
    HWND fg = GetForegroundWindow();
    if (!fg) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    return pid == GetCurrentProcessId();
}

int DetectHeldSupremoKey() {
    // Prefer configured override or remappings.xml if set
    if (g_cfg.manualCancelKeyOverride != 0) {
        return g_cfg.manualCancelKeyOverride;
    }
    if (g_remappedSuperVk != 0 && (GetAsyncKeyState(g_remappedSuperVk) & 0x8000) != 0) {
        return g_remappedSuperVk;
    }
    // Common Supremo keybinds to scan (F1..F12, Z/V/X/C/G/F/Q/E/R/T, mouse buttons, Alt, 1-5, PgUp/PgDn)
    static const int kCandidates[] = {
        0x70, 0x71, 0x72, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7A, 0x7B,
        0x5A, 0x56, 0x58, 0x43, 0x47, 0x46, 0x51, 0x45, 0x52, 0x54,
        0x04, 0x05, 0x06, 0xA4, 0xA5, 0x31, 0x32, 0x33, 0x34, 0x35,
        0x21, 0x22
    };
    for (int vk : kCandidates) {
        if ((GetAsyncKeyState(vk) & 0x8000) != 0) {
            return vk;
        }
    }
    return 0;
}

void RefreshRemappedSuperKey() {
    wchar_t userProf[MAX_PATH]{};
    DWORD n = GetEnvironmentVariableW(L"USERPROFILE", userProf, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return;
    std::wstring xmlPath = std::wstring(userProf) + L"\\Documents\\My Games\\Far Cry 6\\remappings.xml";
    const int vk = supremo::LoadSupremoVkFromRemappingsXml(xmlPath);
    if (vk != 0) {
        g_remappedSuperVk = vk;
        LogLine("[Keybind] remappings.xml REMAPPABLE_CONTROL_PLAYER_SUPER -> VK 0x%X", vk);
    }
}

bool IsGamepadCancelComboHeld() {
    if (!g_cfg.manualCancelGamepadCombo) return false;
    if (!g_xinputSearched) {
        g_xinputSearched = true;
        HMODULE hXi = GetModuleHandleW(L"xinput1_4.dll");
        if (!hXi) hXi = LoadLibraryW(L"xinput1_4.dll");
        if (!hXi) hXi = GetModuleHandleW(L"xinput9_1_0.dll");
        if (hXi) {
            g_fnXInputGetState = reinterpret_cast<PFN_XInputGetState>(GetProcAddress(hXi, "XInputGetState"));
        }
    }
    if (!g_fnXInputGetState) return false;
    constexpr uint16_t kXInputLbRb = 0x0300; // LEFT_SHOULDER (0x0100) | RIGHT_SHOULDER (0x0200)
    for (DWORD i = 0; i < 4; ++i) {
        XInputState st{};
        if (g_fnXInputGetState(i, &st) == ERROR_SUCCESS) {
            if ((st.Gamepad.wButtons & kXInputLbRb) == kXInputLbRb) {
                return true;
            }
        }
    }
    return false;
}

void SyncReviveServiceLiveValues(uintptr_t svc) {
    if (!svc || !hook::IsReadableMemory(svc, 0xF0)) return;
    if (g_cfg.enablePriorityOverride) {
        if (g_cfg.overrideCooldown) {
            hook::SafeWrite<float>(svc + 0x8C, 0.0f);
        } else {
            hook::SafeWrite<float>(svc + 0x8C, 10.0f);
        }
        if (g_cfg.overrideDrownAndSwim) {
            hook::SafeWrite<float>(svc + 0xCC, 100.0f);
        } else {
            hook::SafeWrite<float>(svc + 0xCC, 0.4f);
        }
        hook::SafeWrite<float>(svc + 0xDC, 0.0f);
        hook::SafeWrite<float>(svc + 0xE0, g_cfg.postReviveInvulSeconds);
    }
}

void CheckIniHotReload() {
    const bool down = IsGameWindowForeground() && ((GetAsyncKeyState(g_cfg.hotReloadKey) & 0x8000) != 0);
    if (down && !g_prevHotReloadDown) {
        g_cfg = supremo::LoadConfigFromIni(g_iniPath);
        RefreshRemappedSuperKey();
        SyncReviveServiceLiveValues(g_reviveService);
        LogLine("[HotReload] Reloaded fc6_supremo_overhaul.ini (AnimGuard=%d, MedicCombo=%d, EarlyLaunch=%d, BurstDelay=%.2fs, TriadorEnh=%d, PriorityRevive=%d, DownedInvul=%.1fs, PostReviveInvul=%.1fs)",
            g_cfg.protectManualCancelDuringAnim ? 1 : 0,
            g_cfg.enableMedicCombo ? 1 : 0,
            g_cfg.medicEarlyLaunchOnAnimStart ? 1 : 0,
            g_cfg.medicExterminadorBurstSeconds,
            g_cfg.enableTriadorEnhancement ? 1 : 0,
            g_cfg.enablePriorityOverride ? 1 : 0,
            g_cfg.downedInvulSeconds,
            g_cfg.postReviveInvulSeconds);
    }
    g_prevHotReloadDown = down;
}

// ============================================================================
// Native ISuperAbility Factory & Inventory Weapon Trigger Helpers
// ============================================================================

struct RetiredAbility {
    uintptr_t ptr = 0;
    uintptr_t pendingWaveOffset = 0;
};
std::vector<RetiredAbility> g_retiredAbilities;

void DestroyAbilityInstance(uintptr_t ability) {
    if (!ability || !hook::IsReadableMemory(ability, sizeof(uintptr_t))) return;
    uintptr_t vtable = 0;
    if (!hook::SafeRead(ability, vtable) || !hook::IsReadableMemory(vtable, sizeof(uintptr_t))) return;
    uintptr_t dtorAddr = 0;
    if (!hook::SafeRead(vtable, dtorAddr) || !dtorAddr) return;
    reinterpret_cast<PFN_AbilityDtor>(dtorAddr)(ability, 1);
}

void RetireOrDestroyAbility(uintptr_t ability, uintptr_t pendingWaveOffset) {
    if (!ability) return;
    if (pendingWaveOffset != 0 && hook::IsReadableMemory(ability + pendingWaveOffset, sizeof(uintptr_t))) {
        uintptr_t pending = 0;
        if (hook::SafeRead(ability + pendingWaveOffset, pending) && pending != 0) {
            g_retiredAbilities.push_back({ ability, pendingWaveOffset });
            LogLine("[Lifecycle] Deferred destroy of ability=0x%llX (pending wave @ +0x%llX = 0x%llX)",
                static_cast<unsigned long long>(ability),
                static_cast<unsigned long long>(pendingWaveOffset),
                static_cast<unsigned long long>(pending));
            return;
        }
    }
    DestroyAbilityInstance(ability);
}

void PollRetiredAbilities() {
    if (g_retiredAbilities.empty()) return;
    for (auto it = g_retiredAbilities.begin(); it != g_retiredAbilities.end(); ) {
        uintptr_t pending = 0;
        const bool canDestroy =
            !hook::IsReadableMemory(it->ptr + it->pendingWaveOffset, sizeof(uintptr_t)) ||
            (hook::SafeRead(it->ptr + it->pendingWaveOffset, pending) && pending == 0);
        if (canDestroy) {
            LogLine("[Lifecycle] Destroying retired ability=0x%llX cleanly (wave completed)",
                static_cast<unsigned long long>(it->ptr));
            DestroyAbilityInstance(it->ptr);
            it = g_retiredAbilities.erase(it);
        } else {
            ++it;
        }
    }
}

// Copies live transform/position header (+0x08..+0x77) from bpComp's active ISuperAbility
// into a newly allocated auxiliary ability without overwriting +0x78 radius/duration.
void CopyActiveAbilityHeader(uintptr_t bpComp, uintptr_t dstAbility, float abilityRadius) {
    if (!bpComp || !dstAbility || !hook::IsReadableMemory(dstAbility, 0x80)) return;
    uintptr_t liveAbility = 0;
    if (hook::SafeRead(bpComp + kOff_Bp_SuperHandlerAbility, liveAbility) &&
        liveAbility && liveAbility != dstAbility && hook::IsReadableMemory(liveAbility, 0x78))
    {
        uint8_t buf[0x70]{}; // 0x08..0x77 inclusive
        std::memcpy(buf, reinterpret_cast<const void*>(liveAbility + 0x08), sizeof(buf));
        std::memcpy(reinterpret_cast<void*>(dstAbility + 0x08), buf, sizeof(buf));
    }
    const float radiusToWrite = (abilityRadius >= 0.5f) ? abilityRadius : 16.0f;
    hook::SafeWrite<float>(dstAbility + 0x78, radiusToWrite);
    hook::SafeWrite<uint8_t>(dstAbility + 0x7C, 1);
}

// Runs EMP_v9 inside Volta DB swap while temporarily falling back all Volta backpack particle slots'
// bone hashes (`+0x00`, `+0x28`) to `0xFFFFFFFF` (Root) because Medic's backpack mesh lacks
// `fct_backpack_06:rfx_rotor_AIM`, so `SpawnParticle (0x1671d00)` can attach the blue EMP wave.
void __fastcall RunEmpVfxWithRootBoneFallback(uintptr_t empAbility, uintptr_t bpComp) {
    if (!empAbility || !bpComp || !g_fnEmpVfxStart) return;

    struct SavedBoneHash {
        uintptr_t slot = 0;
        uint32_t  h00 = 0;
        uint32_t  h28 = 0;
    };
    SavedBoneHash saved[16]{};
    uint32_t patched = 0;

    if (g_fnDbRefLookup) {
        uintptr_t voltaDb = g_fnDbRefLookup(bpComp + kOff_Bp_DbRef);
        if (voltaDb && hook::IsReadableMemory(voltaDb + 0x568, 0x10)) {
            uintptr_t arrData = 0;
            uint64_t countCap = 0;
            hook::SafeRead(voltaDb + 0x568, arrData);
            hook::SafeRead(voltaDb + 0x570, countCap);
            const uint32_t count = static_cast<uint32_t>((countCap >> 32) & 0x7FFFFFFFULL);
            if (arrData && count > 0 && count <= 16 && hook::IsReadableMemory(arrData, count * 0x60)) {
                for (uint32_t i = 0; i < count; ++i) {
                    const uintptr_t slot = arrData + static_cast<uintptr_t>(i) * 0x60;
                    uint64_t partPtr = 0;
                    if (hook::SafeRead(slot + 0x08, partPtr) && partPtr != ~0ULL) {
                        uint32_t h00 = 0, h28 = 0;
                        hook::SafeRead(slot + 0x00, h00);
                        hook::SafeRead(slot + 0x28, h28);
                        if (h00 != 0xFFFFFFFFU || h28 != 0xFFFFFFFFU) {
                            saved[patched++] = { slot, h00, h28 };
                            hook::SafeWrite<uint32_t>(slot + 0x00, 0xFFFFFFFFU);
                            hook::SafeWrite<uint32_t>(slot + 0x28, 0xFFFFFFFFU);
                        }
                    }
                }
            }
        }
    }

    g_fnEmpVfxStart(empAbility, bpComp);

    for (uint32_t i = 0; i < patched; ++i) {
        hook::SafeWrite<uint32_t>(saved[i].slot + 0x00, saved[i].h00);
        hook::SafeWrite<uint32_t>(saved[i].slot + 0x28, saved[i].h28);
    }
    LogLine("[MedicCombo] EMP_v9 spawned with Root bone fallback (patched=%u)", patched);
}

// Temporarily swaps CDbObjectRef ([bpComp + 0xD8]=backpackId, [bpComp + 0xE0]=1 sentinel),
// instantiates matching ISuperAbility via engine factory, writes exact radius/pose header,
// calls optional pre-activate VFX hook (e.g. EMP_v9) and `fn(ability, bpComp)`, restores original
// ID and cached DB pointer cleanly, and destroys ability unless keepAlive.
uintptr_t InstantiateAndRunAbility(
    uintptr_t bpComp,
    uint64_t backpackId,
    PFN_AbilityActivate fn,
    bool keepAlive = false,
    PFN_AbilityActivate preActivateVfxFn = nullptr,
    float* outRadius = nullptr,
    float maxRadiusCap = 0.0f)
{
    if (!bpComp || !g_fnFactory || !fn) return 0;
    SuperHandlerStub stub{ bpComp, 0 };
    {
        ScopedBackpackDbRefSwap swap(bpComp, backpackId);
        if (!swap.active) return 0;
        g_fnFactory(&stub);
        if (stub.pAbility) {
            float radius = g_fnGetAbilityRadius ? g_fnGetAbilityRadius(bpComp) : 16.0f;
            if (maxRadiusCap > 0.0f && radius > maxRadiusCap) {
                radius = maxRadiusCap;
            }
            if (outRadius) *outRadius = radius;
            CopyActiveAbilityHeader(bpComp, stub.pAbility, radius);
            if (preActivateVfxFn) {
                preActivateVfxFn(stub.pAbility, bpComp);
            }
            fn(stub.pAbility, bpComp);
        }
    }

    if (!keepAlive && stub.pAbility) {
        DestroyAbilityInstance(stub.pAbility);
        return 0;
    }
    return stub.pAbility;
}

uintptr_t GetLocalEntityHandle(uintptr_t bpComp, uintptr_t* outEntity);
uintptr_t GetEquippedBackpackWeaponEntity(uintptr_t bpComp);

void ResetActiveArtilleryState() {
    g_wpnFirstSeenSec          = 0.0;
    g_calledMortarInitForStrat = 0;
    g_activeArtWpnEnt          = 0;
    g_activeArtStrat           = 0;
    g_activeArtIsExt           = false;
    g_lastBurstTimer           = -1.0f;
    g_burstStartedSec          = 0.0;
    g_burstDriveCount          = 0;
}

uintptr_t GetWeaponComponentFromEntity(uintptr_t wpnEnt) {
    if (!wpnEnt || !hook::IsReadableMemory(wpnEnt, 0xD0)) return 0;
    uintptr_t fastTbl = 0;
    hook::SafeRead(wpnEnt + 0xC8, fastTbl);
    if (fastTbl && g_fnGetWpnCompFast) {
        return g_fnGetWpnCompFast(fastTbl, wpnEnt + 0xA8, 0);
    }
    if (g_fnGetWpnCompType && g_fnGetEntityCompSlow) {
        uintptr_t typeObj = g_fnGetWpnCompType();
        uint32_t tid = 0;
        if (typeObj && hook::SafeRead(typeObj + 0x20, tid)) {
            return g_fnGetEntityCompSlow(wpnEnt, &tid);
        }
    }
    return 0;
}

// Mirrors vanilla Artillery_v1 (0x25da860): loads ammo into clip, scans targets via
// CollectArtilleryTargets, pads with InvalidEntityHandle up to magazine capacity, sets aimPos,
// and writes targets into CArtilleryFireStrategy so Artillery_v12 fires real projectiles.
void PrepareArtilleryWeaponBeforeFire(uintptr_t bpComp, uintptr_t wpnEnt, bool isExt) {
    if (!bpComp || !wpnEnt) return;
    uintptr_t wpnComp = GetWeaponComponentFromEntity(wpnEnt);
    if (!wpnComp || !hook::IsReadableMemory(wpnComp, 0x1A8)) {
        LogLine("[MedicSalvo] Prepare failed: wpnComp=0x%llX unreadable", static_cast<unsigned long long>(wpnComp));
        return;
    }

    uint32_t ammoBefore = 0;
    hook::SafeRead(wpnComp + 0x17C, ammoBefore);
    uint32_t cap = g_fnGetMagCapacity ? g_fnGetMagCapacity(wpnComp, 0) : 0;
    if (cap == 0) {
        cap = isExt ? 5U : 3U;
    }
    if (g_fnSetAmmoInClip) {
        g_fnSetAmmoInClip(wpnComp, cap);
    }
    uint32_t ammoAfter = 0;
    hook::SafeRead(wpnComp + 0x17C, ammoAfter);

    uintptr_t fireStrat = 0;
    hook::SafeRead(wpnComp + 0x198, fireStrat);
    uintptr_t artStrat = (fireStrat && g_fnCastArtilleryStrat) ? g_fnCastArtilleryStrat(fireStrat) : 0;
    if (!artStrat || !hook::IsReadableMemory(artStrat, 0xA40)) {
        LogLine("[MedicSalvo] Prepare failed: artStrat=0x%llX (fireStrat=0x%llX) unreadable",
            static_cast<unsigned long long>(artStrat),
            static_cast<unsigned long long>(fireStrat));
        return;
    }

    DuniaVec16 collected{};
    if (g_fnCollectArtilleryTargets) {
        g_fnCollectArtilleryTargets(artStrat, bpComp + kOff_Bp_EntityWrapper, &collected);
    }
    const uint32_t collectedCount = static_cast<uint32_t>((collected.countCap >> 32) & 0x7FFFFFFFULL);

    uintptr_t paddedBuf[16]{};
    uint32_t paddedCount = 0;
    const uint32_t toCopy = std::min<uint32_t>(collectedCount, 16U);
    if (toCopy > 0 && collected.data && hook::IsReadableMemory(collected.data, toCopy * sizeof(uintptr_t))) {
        for (uint32_t i = 0; i < toCopy; ++i) {
            uintptr_t handleWrapper = 0;
            hook::SafeRead(collected.data + static_cast<uintptr_t>(i) * sizeof(uintptr_t), handleWrapper);
            if (handleWrapper) {
                paddedBuf[paddedCount++] = handleWrapper;
            }
        }
    }

    const uint32_t targetCount = std::min<uint32_t>(std::max<uint32_t>(paddedCount, cap), 16U);
    const uintptr_t invalidHandleWrapper = g_gameBase + kRva_Global_InvalidEntHandle;
    while (paddedCount < targetCount) {
        paddedBuf[paddedCount++] = invalidHandleWrapper;
    }

    float aimPos[3]{ 0.0f, 0.0f, 0.0f };
    hook::SafeRead(artStrat + 0x894, aimPos[0]);
    hook::SafeRead(artStrat + 0x898, aimPos[1]);
    hook::SafeRead(artStrat + 0x89C, aimPos[2]);
    const float aimLenSq = aimPos[0] * aimPos[0] + aimPos[1] * aimPos[1] + aimPos[2] * aimPos[2];
    if (aimLenSq < 1.0f) {
        uintptr_t localEnt = 0;
        GetLocalEntityHandle(bpComp, &localEnt);
        if (localEnt && hook::IsReadableMemory(localEnt + 0x40, 0x30)) {
            float pos[3]{}, fwd[3]{};
            hook::SafeRead(localEnt + 0x60, pos[0]);
            hook::SafeRead(localEnt + 0x64, pos[1]);
            hook::SafeRead(localEnt + 0x68, pos[2]);
            hook::SafeRead(localEnt + 0x40, fwd[0]);
            hook::SafeRead(localEnt + 0x44, fwd[1]);
            hook::SafeRead(localEnt + 0x48, fwd[2]);
            const float fwdLenSq = fwd[0] * fwd[0] + fwd[1] * fwd[1] + fwd[2] * fwd[2];
            if (fwdLenSq < 0.25f || fwdLenSq > 2.25f) {
                fwd[0] = 0.0f;
                fwd[1] = 1.0f;
                fwd[2] = 0.0f;
            }
            aimPos[0] = pos[0] + fwd[0] * 25.0f;
            aimPos[1] = pos[1] + fwd[1] * 25.0f;
            aimPos[2] = pos[2] + fwd[2] * 25.0f + 1.0f;
            hook::SafeWrite<float>(artStrat + 0x894, aimPos[0]);
            hook::SafeWrite<float>(artStrat + 0x898, aimPos[1]);
            hook::SafeWrite<float>(artStrat + 0x89C, aimPos[2]);
            hook::SafeWrite<uint8_t>(artStrat + 0x8CE, 1);
        }
    }

    const DuniaVec16 paddedVec{
        reinterpret_cast<uintptr_t>(paddedBuf),
        static_cast<uint64_t>(paddedCount) << 32
    };
    if (g_fnSetArtilleryTargets) {
        g_fnSetArtilleryTargets(artStrat, aimPos, &paddedVec);
    }
    if (collected.data && g_fnFreeTargetVec) {
        g_fnFreeTargetVec(&collected);
    }

    LogLine("[MedicSalvo] Prepared wpnComp=0x%llX artStrat=0x%llX cap=%u ammo=%u->%u targets=%u(padded=%u) aim=(%.1f,%.1f,%.1f)",
        static_cast<unsigned long long>(wpnComp),
        static_cast<unsigned long long>(artStrat),
        cap, ammoBefore, ammoAfter, collectedCount, paddedCount,
        aimPos[0], aimPos[1], aimPos[2]);
}

void ReadArtilleryPoolCounts(uintptr_t artStrat, uint64_t& outReady, uint32_t& outPending, int32_t& outMode3E0) {
    int32_t mode3E0 = 1;
    hook::SafeRead(artStrat + 0x3E0, mode3E0);
    const uintptr_t poolOff = (mode3E0 != 0) ? 0x8D8 : 0x970;
    uint64_t readyCount = 0;
    uint64_t pendingCountCap = 0;
    hook::SafeRead(artStrat + poolOff + 0x68, readyCount);
    hook::SafeRead(artStrat + poolOff + 0x78, pendingCountCap);
    outReady = readyCount;
    outPending = static_cast<uint32_t>((pendingCountCap >> 32) & 0x7FFFFFFFULL);
    outMode3E0 = mode3E0;
}

uintptr_t ResolveArtilleryStrat(uintptr_t curWpnEnt, uintptr_t* outWpnComp = nullptr) {
    if (outWpnComp) *outWpnComp = 0;
    uintptr_t wpnComp = GetWeaponComponentFromEntity(curWpnEnt);
    if (!wpnComp || !hook::IsReadableMemory(wpnComp, 0x1A8)) return 0;
    if (outWpnComp) *outWpnComp = wpnComp;
    uintptr_t fireStrat = 0;
    if (!hook::SafeRead(wpnComp + 0x198, fireStrat) || !fireStrat || !g_fnCastArtilleryStrat) return 0;
    uintptr_t artStrat = g_fnCastArtilleryStrat(fireStrat);
    if (!artStrat || !hook::IsReadableMemory(artStrat, 0xA40)) return 0;
    return artStrat;
}

bool PumpAndCheckArtilleryReady(uintptr_t curWpnEnt, bool isExt, double now) {
    if (!curWpnEnt) return false;
    if (g_wpnFirstSeenSec == 0.0) {
        g_wpnFirstSeenSec = now;
    }
    const double seenElapsed = now - g_wpnFirstSeenSec;

    uintptr_t wpnComp = 0;
    uintptr_t artStrat = ResolveArtilleryStrat(curWpnEnt, &wpnComp);
    if (!wpnComp || !artStrat) {
        return seenElapsed >= 1.10;
    }

    const uintptr_t holder = g_fnGetWeaponHolder ? g_fnGetWeaponHolder(wpnComp) : 0;
    uint32_t cap = g_fnGetMagCapacity ? g_fnGetMagCapacity(wpnComp, 0) : 0;
    if (cap == 0) {
        cap = isExt ? 5U : 3U;
    }

    uint64_t readyCount = 0;
    uint32_t pendingCount = 0;
    int32_t mode3E0 = 1;
    ReadArtilleryPoolCounts(artStrat, readyCount, pendingCount, mode3E0);

    if (readyCount == 0 && pendingCount == 0 && g_fnMortarInit && g_calledMortarInitForStrat != artStrat) {
        g_calledMortarInitForStrat = artStrat;
        g_fnMortarInit(artStrat);
        ReadArtilleryPoolCounts(artStrat, readyCount, pendingCount, mode3E0);
        LogLine("[MedicSalvo] Pool empty -> called Mortar_v50 (isExt=%d artStrat=0x%llX pool=%llu/%u mode3E0=%d)",
            isExt ? 1 : 0,
            static_cast<unsigned long long>(artStrat),
            static_cast<unsigned long long>(readyCount),
            pendingCount, mode3E0);
    }

    if (pendingCount > 0 && g_fnPoolUpdate) {
        g_fnPoolUpdate(artStrat + 0x8D8);
        g_fnPoolUpdate(artStrat + 0x970);
        ReadArtilleryPoolCounts(artStrat, readyCount, pendingCount, mode3E0);
    }

    if (holder != 0 && readyCount >= cap) {
        LogLine("[MedicSalvo] Pool ready in %.0fms (isExt=%d holder=0x%llX pool=%llu/%u cap=%u)",
            seenElapsed * 1000.0, isExt ? 1 : 0,
            static_cast<unsigned long long>(holder),
            static_cast<unsigned long long>(readyCount),
            pendingCount, cap);
        return true;
    }
    if (holder != 0 && readyCount > 0 && seenElapsed >= 0.35) {
        LogLine("[MedicSalvo] Pool partial-ready after %.0fms (isExt=%d pool=%llu/%u cap=%u)",
            seenElapsed * 1000.0, isExt ? 1 : 0,
            static_cast<unsigned long long>(readyCount),
            pendingCount, cap);
        return true;
    }
    if (seenElapsed >= 0.90) {
        LogLine("[MedicSalvo] Pool wait fallback after %.0fms (isExt=%d holder=0x%llX pool=%llu/%u cap=%u)",
            seenElapsed * 1000.0, isExt ? 1 : 0,
            static_cast<unsigned long long>(holder),
            static_cast<unsigned long long>(readyCount),
            pendingCount, cap);
        return true;
    }
    return false;
}

void LogAndTrackPostFire(uintptr_t curWpnEnt, bool isExt, double now) {
    uintptr_t wpnComp = 0;
    uintptr_t artStrat = ResolveArtilleryStrat(curWpnEnt, &wpnComp);
    if (!wpnComp || !artStrat) return;

    const uintptr_t holder = g_fnGetWeaponHolder ? g_fnGetWeaponHolder(wpnComp) : 0;
    int h140 = -1;
    if (holder && hook::IsReadableMemory(holder, sizeof(uintptr_t))) {
        uintptr_t hvtable = 0;
        uintptr_t fn140 = 0;
        if (hook::SafeRead(holder, hvtable) && hook::SafeRead(hvtable + 0x140, fn140) && fn140) {
            using PFN_Holder140 = bool(__fastcall*)(uintptr_t);
            h140 = reinterpret_cast<PFN_Holder140>(fn140)(holder) ? 1 : 0;
        }
    }

    uint8_t usePrim = 0;
    uint32_t ammoNow = 0;
    hook::SafeRead(wpnComp + 0x195, usePrim);
    hook::SafeRead(wpnComp + 0x17C, ammoNow);

    uint64_t readyCount = 0;
    uint32_t pendingCount = 0;
    int32_t mode3E0 = 1;
    ReadArtilleryPoolCounts(artStrat, readyCount, pendingCount, mode3E0);

    uint8_t burstActive = 0;
    float burstTimer = 0.0f;
    uint64_t schedCountCap = 0;
    hook::SafeRead(artStrat + 0xA08, burstActive);
    hook::SafeRead(artStrat + 0xA0C, burstTimer);
    hook::SafeRead(artStrat + 0xA28, schedCountCap);
    const uint32_t burstSchedCount = static_cast<uint32_t>((schedCountCap >> 32) & 0x7FFFFFFFULL);

    LogLine("[MedicSalvo] PostFire isExt=%d holder=0x%llX h140=%d prim=%u mode3E0=%d pool=%llu/%u burst=%u timer=%.2f sched=%u ammo=%u",
        isExt ? 1 : 0,
        static_cast<unsigned long long>(holder),
        h140,
        static_cast<unsigned>(usePrim),
        mode3E0,
        static_cast<unsigned long long>(readyCount),
        pendingCount,
        static_cast<unsigned>(burstActive),
        burstTimer,
        burstSchedCount,
        ammoNow);

    g_activeArtWpnEnt = curWpnEnt;
    g_activeArtStrat  = artStrat;
    g_activeArtIsExt  = isExt;
    g_lastBurstTimer  = burstTimer;
    g_burstStartedSec = now;
    g_burstDriveCount = 0;
}

void DriveActiveArtilleryBurst(uintptr_t bpComp, float dt, double now) {
    if (g_activeArtStrat == 0) return;

    const uintptr_t curWpnEnt = GetEquippedBackpackWeaponEntity(bpComp);
    if (curWpnEnt == 0 || curWpnEnt != g_activeArtWpnEnt) {
        g_activeArtStrat = 0;
        g_activeArtWpnEnt = 0;
        return;
    }

    uintptr_t wpnComp = 0;
    uintptr_t artStrat = ResolveArtilleryStrat(curWpnEnt, &wpnComp);
    if (!wpnComp || artStrat != g_activeArtStrat || !hook::IsReadableMemory(artStrat, 0xA40)) {
        g_activeArtStrat = 0;
        g_activeArtWpnEnt = 0;
        return;
    }

    uint8_t burstActive = 0;
    float burstTimer = 0.0f;
    uint64_t schedCountCap = 0;
    uint32_t ammoNow = 0;
    hook::SafeRead(artStrat + 0xA08, burstActive);
    hook::SafeRead(artStrat + 0xA0C, burstTimer);
    hook::SafeRead(artStrat + 0xA28, schedCountCap);
    hook::SafeRead(wpnComp + 0x17C, ammoNow);
    const uint32_t burstSchedCount = static_cast<uint32_t>((schedCountCap >> 32) & 0x7FFFFFFFULL);

    uint64_t readyCount = 0;
    uint32_t pendingCount = 0;
    int32_t mode3E0 = 1;
    ReadArtilleryPoolCounts(artStrat, readyCount, pendingCount, mode3E0);

    if (pendingCount > 0 && readyCount < burstSchedCount && g_fnPoolUpdate) {
        g_fnPoolUpdate(artStrat + 0x8D8);
        g_fnPoolUpdate(artStrat + 0x970);
        ReadArtilleryPoolCounts(artStrat, readyCount, pendingCount, mode3E0);
    }

    if (burstActive != 0 && burstSchedCount > 0 && ammoNow > 0 && (now - g_burstStartedSec) < 3.0) {
        const float timerDelta = std::fabs(burstTimer - g_lastBurstTimer);
        if ((now - g_burstStartedSec) >= 0.04 && timerDelta < 1e-5f && g_fnMortarUpdate) {
            const float safeDt = (dt > 0.001f && dt < 0.20f) ? dt : 0.016f;
            g_fnMortarUpdate(artStrat, safeDt, 2U);

            float burstTimer2 = burstTimer;
            uint64_t schedCountCap2 = schedCountCap;
            uint32_t ammoNow2 = ammoNow;
            hook::SafeRead(artStrat + 0xA0C, burstTimer2);
            hook::SafeRead(artStrat + 0xA28, schedCountCap2);
            hook::SafeRead(wpnComp + 0x17C, ammoNow2);
            const uint32_t burstSched2 = static_cast<uint32_t>((schedCountCap2 >> 32) & 0x7FFFFFFFULL);

            uint64_t readyCount2 = 0;
            uint32_t pendingCount2 = 0;
            int32_t mode3E0_2 = 1;
            ReadArtilleryPoolCounts(artStrat, readyCount2, pendingCount2, mode3E0_2);

            if (g_burstDriveCount == 0 || ammoNow2 != ammoNow || burstSched2 != burstSchedCount) {
                LogLine("[MedicSalvo] Drive Mortar_v48 (#%u isExt=%d): timer=%.2f->%.2f sched=%u->%u ammo=%u->%u pool=%llu/%u",
                    g_burstDriveCount,
                    g_activeArtIsExt ? 1 : 0,
                    burstTimer, burstTimer2,
                    burstSchedCount, burstSched2,
                    ammoNow, ammoNow2,
                    static_cast<unsigned long long>(readyCount2),
                    pendingCount2);
            }
            ++g_burstDriveCount;
            g_lastBurstTimer = burstTimer2;
        } else {
            g_lastBurstTimer = burstTimer;
        }
    } else {
        LogLine("[MedicSalvo] Burst finished (isExt=%d elapsed=%.2fs driven=%u burst=%u sched=%u ammo=%u pool=%llu/%u)",
            g_activeArtIsExt ? 1 : 0,
            now - g_burstStartedSec,
            g_burstDriveCount,
            static_cast<unsigned>(burstActive),
            burstSchedCount,
            ammoNow,
            static_cast<unsigned long long>(readyCount),
            pendingCount);
        if (!g_activeArtIsExt && g_tempWpnCleanupAtSec > 0.0) {
            g_tempWpnCleanupAtSec = std::min(g_tempWpnCleanupAtSec, now + 0.6);
        }
        g_activeArtStrat = 0;
        g_activeArtWpnEnt = 0;
    }
}

bool AddAndEquipBackpackWeapon(uintptr_t bpComp, uint64_t weaponItemId) {
    if (!bpComp || !g_fnGetInventory) return false;
    uintptr_t inv = g_fnGetInventory(bpComp);
    if (!inv || !hook::IsReadableMemory(inv, sizeof(uintptr_t))) {
        LogLine("[MedicSalvo] AddAndEquip failed: inv=0x%llX unreadable", static_cast<unsigned long long>(inv));
        return false;
    }
    uintptr_t vtable = 0;
    if (!hook::SafeRead(inv, vtable) || !hook::IsReadableMemory(vtable + 0x5D8, sizeof(uintptr_t))) {
        LogLine("[MedicSalvo] AddAndEquip failed: inv vtable=0x%llX unreadable", static_cast<unsigned long long>(vtable));
        return false;
    }

    using PFN_AddItem    = uint64_t(__fastcall*)(uintptr_t inv, uint64_t itemId, uint32_t flags);
    using PFN_EquipBpWpn = bool(__fastcall*)(uintptr_t inv, uint64_t itemId);

    uintptr_t addAddr = 0, equipAddr = 0;
    if (!hook::SafeRead(vtable + 0x180, addAddr) || !hook::SafeRead(vtable + 0x5D0, equipAddr)) return false;
    if (!addAddr || !equipAddr) return false;

    const uint64_t addRes = reinterpret_cast<PFN_AddItem>(addAddr)(inv, weaponItemId, 0);
    const bool eqOk = reinterpret_cast<PFN_EquipBpWpn>(equipAddr)(inv, weaponItemId);
    if (weaponItemId == supremo::kWpnArtilleryStrike) g_addedTempExtWpn = true;
    if (weaponItemId == supremo::kWpnPoisonStrike)    g_addedTempFanWpn = true;
    LogLine("[MedicSalvo] AddAndEquip inv=0x%llX itemId=%llu addRes=0x%llX eqOk=%d (vtable+0x5D0)",
        static_cast<unsigned long long>(inv),
        static_cast<unsigned long long>(weaponItemId),
        static_cast<unsigned long long>(addRes),
        eqOk ? 1 : 0);
    return eqOk;
}

bool RemoveSingleTempBackpackWeapon(uintptr_t bpComp, uint64_t itemId) {
    if (!bpComp || !g_fnGetInventory) return false;
    uintptr_t inv = g_fnGetInventory(bpComp);
    uintptr_t vtable = 0;
    uintptr_t removeAddr = 0;
    if (inv && hook::SafeRead(inv, vtable) && hook::SafeRead(vtable + 0x190, removeAddr) && removeAddr) {
        using PFN_RemoveItem = void(__fastcall*)(uintptr_t inv, uint64_t itemId, uint32_t count, uint32_t flags);
        reinterpret_cast<PFN_RemoveItem>(removeAddr)(inv, itemId, 1, 0);
        return true;
    }
    return false;
}

void CleanupTempBackpackWeapons(uintptr_t bpComp) {
    ResetActiveArtilleryState();
    if (!g_addedTempExtWpn && !g_addedTempFanWpn) return;
    g_tempWpnCleanupAtSec = 0.0;
    const bool hadExt = g_addedTempExtWpn;
    const bool hadFan = g_addedTempFanWpn;
    if (bpComp) {
        if (hadExt) RemoveSingleTempBackpackWeapon(bpComp, supremo::kWpnArtilleryStrike);
        if (hadFan) RemoveSingleTempBackpackWeapon(bpComp, supremo::kWpnPoisonStrike);
        LogLine("[MedicSalvo] Removed temporary backpack weapons cleanly (ext=%d, fan=%d)",
            hadExt ? 1 : 0, hadFan ? 1 : 0);
    }
    g_addedTempExtWpn = false;
    g_addedTempFanWpn = false;
}

void CleanupMedicAuxAbilities(uintptr_t bpComp) {
    if (g_medicEmpAbility) {
        if (bpComp) {
            ScopedBackpackDbRefSwap swap(bpComp, supremo::kBpVolta);
            if (swap.active) {
                hook::SafeWrite<uint8_t>(g_medicEmpAbility + 0x7C, 0);
                if (g_fnBaseVfxStop) g_fnBaseVfxStop(g_medicEmpAbility, bpComp);
                if (g_fnEmpDeactivate) g_fnEmpDeactivate(g_medicEmpAbility, bpComp);
            }
        }
        RetireOrDestroyAbility(g_medicEmpAbility, kOff_Emp_PendingWavePtr);
        g_medicEmpAbility = 0;
    }
    if (g_medicFirebombAbility) {
        if (bpComp) {
            ScopedBackpackDbRefSwap swap(bpComp, supremo::kBpFurioso);
            if (swap.active) {
                hook::SafeWrite<uint8_t>(g_medicFirebombAbility + 0x7C, 0);
                if (g_fnFirebombDeactivate) g_fnFirebombDeactivate(g_medicFirebombAbility, bpComp);
            }
        }
        RetireOrDestroyAbility(g_medicFirebombAbility, kOff_Firebomb_PendingWavePtr);
        g_medicFirebombAbility = 0;
    }
    g_medicAuxUntilSec = 0.0;
}

uintptr_t GetEquippedBackpackWeaponEntity(uintptr_t bpComp) {
    if (!bpComp || !g_fnGetBackpackWeapon) return 0;
    uint64_t outHandle[2]{ 0, 0 };
    g_fnGetBackpackWeapon(bpComp, outHandle);
    if (!outHandle[0]) return 0;
    uintptr_t wpnEnt = 0;
    if (!hook::SafeRead(static_cast<uintptr_t>(outHandle[0]) + 0x08, wpnEnt)) return 0;
    return wpnEnt;
}

void CleanupTriadorMedicAbility(uintptr_t bpComp) {
    if (!g_triadorMedicAbility) return;
    if (bpComp && g_fnMedicDeactivate) {
        ScopedBackpackDbRefSwap swap(bpComp, supremo::kBpMedic);
        if (swap.active) {
            g_fnMedicDeactivate(g_triadorMedicAbility, bpComp);
        }
    }
    DestroyAbilityInstance(g_triadorMedicAbility);
    g_triadorMedicAbility = 0;
}

void TriggerInstantExtinguish(uintptr_t bpComp) {
    if (!bpComp || !g_fnFactory || !g_fnMedicUpdate) return;
    SuperHandlerStub stub{ bpComp, 0 };
    {
        ScopedBackpackDbRefSwap swap(bpComp, supremo::kBpMedic);
        if (!swap.active) return;
        g_fnFactory(&stub);
        if (stub.pAbility) {
            if (g_fnMedicActivate) g_fnMedicActivate(stub.pAbility, bpComp);
            g_fnMedicUpdate(stub.pAbility, 0.016f, bpComp);
            if (g_fnMedicDeactivate) g_fnMedicDeactivate(stub.pAbility, bpComp);
        }
    }
    if (stub.pAbility) {
        DestroyAbilityInstance(stub.pAbility);
    }
}

uintptr_t GetLocalEntityHandle(uintptr_t bpComp, uintptr_t* outEntity) {
    if (!bpComp || !outEntity) return 0;
    uintptr_t wrapper = 0;
    if (!hook::SafeRead(bpComp + kOff_Bp_EntityWrapper, wrapper) || !wrapper) return 0;
    if (!hook::IsReadableMemory(wrapper, 0x10)) return 0;
    uintptr_t ent = 0;
    if (!hook::SafeRead(wrapper + 0x08, ent) || !ent) return 0;
    if (!hook::IsReadableMemory(ent, 0xD0)) return 0;
    *outEntity = ent;
    // Engine helpers (GetCounters / GetPawn / IsSuperReadyForSelfRevive) expect
    // `const uintptr_t* targetHandle` where `*targetHandle == wrapper` and `*(wrapper + 0x08) == entity`.
    return bpComp + kOff_Bp_EntityWrapper;
}

void RefreshPlayerCountersFromBackpack(uintptr_t bpComp) {
    uintptr_t ent = 0;
    uintptr_t handle = GetLocalEntityHandle(bpComp, &ent);
    if (handle && g_fnGetCounters) {
        uintptr_t c = g_fnGetCounters(reinterpret_cast<const uintptr_t*>(handle));
        if (c) g_playerCounters = c;
    }
}

uint32_t GetLocalPlayerLifeState() {
    if (!g_playerCounters || !hook::IsReadableMemory(g_playerCounters, sizeof(uintptr_t))) return 0;
    uintptr_t vtable = 0;
    uintptr_t getLifeAddr = 0;
    if (hook::SafeRead(g_playerCounters, vtable) && hook::SafeRead(vtable + 0x138, getLifeAddr) && getLifeAddr) {
        using PFN_GetLifeState = uint32_t(__fastcall*)(uintptr_t);
        return reinterpret_cast<PFN_GetLifeState>(getLifeAddr)(g_playerCounters);
    }
    return 0;
}

bool IsManualCancelProtected(double now) {
    if (!g_cfg.protectManualCancelDuringAnim) return false;
    if (now < g_animProtectUntilSec) return true;
    if (g_medicSalvo.stage != supremo::MedicSalvoStage::Idle) return true;
    if (g_activeArtStrat != 0) return true;
    return false;
}

void PerformManualCancel(uintptr_t bpComp) {
    if (!bpComp || !g_fnStopSuper) return;
    LogLine("[ManualCancel] Stopping active Super on bpComp=0x%llX", static_cast<unsigned long long>(bpComp));
    CleanupTriadorMedicAbility(bpComp);
    CleanupMedicAuxAbilities(bpComp);
    CleanupTempBackpackWeapons(bpComp);
    ResetActiveArtilleryState();
    g_medicSalvo = supremo::MedicSalvoState{};
    g_wpnEntBeforeEquip = 0;
    g_animProtectUntilSec = 0.0;
    g_prevSuperActive = false;
    g_cancelTriggerGuard++;
    g_fnStopSuper(bpComp);
    g_cancelTriggerGuard--;
}

void ExtendSelfDamageImmunity(double now) {
    if (g_cfg.selfDamageImmunitySeconds > 0.0f) {
        const double until = now + static_cast<double>(g_cfg.selfDamageImmunitySeconds);
        if (until > g_selfDamageImmuneUntilSec) {
            g_selfDamageImmuneUntilSec = until;
        }
    }
}

void ArmMedicSalvo(double now, const char* sourceTag) {
    ExtendSelfDamageImmunity(now);
    ResetActiveArtilleryState();
    if (!g_cfg.medicFireExterminadorRockets && !g_cfg.medicFireFantasmaPoison) {
        return;
    }
    g_medicSalvo.fireExterminador = g_cfg.medicFireExterminadorRockets;
    g_medicSalvo.fireFantasma     = g_cfg.medicFireFantasmaPoison;
    g_medicSalvo.stage            = g_cfg.medicFireExterminadorRockets
                                    ? supremo::MedicSalvoStage::EquipExterminador
                                    : supremo::MedicSalvoStage::EquipFantasma;
    g_medicSalvo.stageEnterSec    = now;
    g_wpnEntBeforeEquip           = 0;
    LogLine("[MedicSalvo] Armed from %s (Rockets=%d, Poison=%d, BurstDelay=%.2fs)",
        sourceTag,
        g_cfg.medicFireExterminadorRockets ? 1 : 0,
        g_cfg.medicFireFantasmaPoison ? 1 : 0,
        g_cfg.medicExterminadorBurstSeconds);
}

// ============================================================================
// Hook Detours
// ============================================================================

void __fastcall Detour_OnEnterSupremoState(uintptr_t stateObj, uintptr_t playerEntity) {
    g_origOnEnterSupremoState(stateObj, playerEntity);

    if (!g_activeBpComp || !playerEntity) {
        return;
    }
    uintptr_t localEnt = 0;
    uintptr_t handle = GetLocalEntityHandle(g_activeBpComp, &localEnt);
    uintptr_t localPawn = (handle && g_fnGetPawn)
        ? g_fnGetPawn(reinterpret_cast<const uintptr_t*>(handle))
        : 0;
    if (!handle || (localEnt != playerEntity && localPawn != playerEntity)) {
        LogLine("[OnEnterSupremoState] Ignored (playerEntity=0x%llX localEnt=0x%llX localPawn=0x%llX)",
            static_cast<unsigned long long>(playerEntity),
            static_cast<unsigned long long>(localEnt),
            static_cast<unsigned long long>(localPawn));
        return;
    }
    uint64_t equippedId = 0;
    if (!hook::SafeRead(g_activeBpComp + kOff_Bp_DbRef, equippedId)) {
        return;
    }

    const double now = NowSeconds();
    const bool isSelfRevive = (GetLocalPlayerLifeState() == 1);
    const double protectUntil = now + supremo::GetSuperAnimProtectionSeconds(equippedId, isSelfRevive);
    if (protectUntil > g_animProtectUntilSec) {
        g_animProtectUntilSec = protectUntil;
    }

    const int detectedVk = DetectHeldSupremoKey();
    if (detectedVk != 0) {
        g_detectedSuperVk = detectedVk;
    }
    g_superStartSec = now;
    g_prevCancelKeyDown = true;

    if (!g_cfg.enableMedicCombo || !g_cfg.medicEarlyLaunchOnAnimStart || equippedId != supremo::kBpMedic) {
        return;
    }

    if (g_medicSalvo.stage == supremo::MedicSalvoStage::Idle && (now - g_earlySalvoArmedSec) > 0.50) {
        ArmMedicSalvo(now, "AnimStart(t=0.00s)");
        g_earlySalvoArmedSec = now;
    }
}

void __fastcall Detour_StartSuper(uintptr_t bpComp) {
    g_activeBpComp = bpComp;
    RefreshPlayerCountersFromBackpack(bpComp);

    uint64_t equippedId = 0;
    hook::SafeRead(bpComp + kOff_Bp_DbRef, equippedId);

    uint8_t wasActive = 0;
    hook::SafeRead(bpComp + kOff_Bp_SuperActive, wasActive);
    if (wasActive != 0) {
        // Refresh-Only Duration: reset stored ready/end timestamp so vanilla StartSuper computes now + duration
        hook::SafeWrite<float>(bpComp + kOff_Bp_ReadyTime, 0.0f);
    }

    const int detectedVk = DetectHeldSupremoKey();
    if (detectedVk != 0) {
        g_detectedSuperVk = detectedVk;
    }
    const double startNow = NowSeconds();
    if (wasActive == 0 && startNow >= g_animProtectUntilSec) {
        g_animProtectUntilSec = startNow + supremo::GetPostActivateAnimFallbackSeconds(equippedId);
    }
    g_superStartSec = startNow;
    g_prevCancelKeyDown = true; // key is currently pressed -> require release before second press cancels

    LogLine("[StartSuper] Enter bpComp=0x%llX equippedId=%llu wasActive=%u",
        static_cast<unsigned long long>(bpComp),
        static_cast<unsigned long long>(equippedId),
        static_cast<unsigned>(wasActive));

    g_origStartSuper(bpComp);

    const double now = NowSeconds();
    if (equippedId == supremo::kBpMedic && g_cfg.enableMedicCombo) {
        ExtendSelfDamageImmunity(now);
        CleanupMedicAuxAbilities(bpComp);
        LogLine("[MedicCombo] Firing sub-abilities (bpComp=0x%llX, Refreshed=%d)...",
            static_cast<unsigned long long>(bpComp), wasActive ? 1 : 0);
        if (g_cfg.medicGrantGladiadorOverheal) {
            InstantiateAndRunAbility(bpComp, supremo::kBpGladiador, g_fnAdrenalineActivate, false);
        }
        float empRadius = 0.0f;
        float fbRadius = 0.0f;
        if (g_cfg.medicFireVoltaEmp) {
            g_medicEmpAbility = InstantiateAndRunAbility(
                bpComp, supremo::kBpVolta, g_fnEmpActivate, true, RunEmpVfxWithRootBoneFallback, &empRadius, 24.0f);
        }
        if (g_cfg.medicFireFuriosoBlast) {
            g_medicFirebombAbility = InstantiateAndRunAbility(
                bpComp, supremo::kBpFurioso, g_fnFirebombActivate, true, nullptr, &fbRadius);
        }
        if (g_medicEmpAbility || g_medicFirebombAbility) {
            g_medicAuxUntilSec = now + 2.0;
            g_nextEmpPulseSec  = now + 0.25;
            g_empPulseEndSec   = now + 1.5;
        } else {
            g_medicAuxUntilSec = 0.0;
            g_nextEmpPulseSec  = 0.0;
            g_empPulseEndSec   = 0.0;
        }
        if (wasActive != 0 || (g_medicSalvo.stage == supremo::MedicSalvoStage::Idle && (now - g_earlySalvoArmedSec) > 2.5)) {
            ArmMedicSalvo(now, wasActive ? "StartSuperRefresh" : "StartSuperFallback");
        }
        LogLine("[MedicCombo] ActivateSuper(t=0.90s) DONE (EMP=%d/0x%llX r=%.1fm, Firebomb=%d/0x%llX r=%.1fm, Overheal=%d, Rockets=%d, Poison=%d, Refreshed=%d)",
            g_cfg.medicFireVoltaEmp ? 1 : 0,
            static_cast<unsigned long long>(g_medicEmpAbility),
            empRadius,
            g_cfg.medicFireFuriosoBlast ? 1 : 0,
            static_cast<unsigned long long>(g_medicFirebombAbility),
            fbRadius,
            g_cfg.medicGrantGladiadorOverheal ? 1 : 0,
            g_cfg.medicFireExterminadorRockets ? 1 : 0,
            g_cfg.medicFireFantasmaPoison ? 1 : 0,
            wasActive ? 1 : 0);
    } else if (equippedId == supremo::kBpTriada && g_cfg.enableTriadorEnhancement) {
        if (g_cfg.triadorGrantGladiadorOverheal) {
            InstantiateAndRunAbility(bpComp, supremo::kBpGladiador, g_fnAdrenalineActivate, false);
        }
        if (g_cfg.triadorContinuousAreaHeal && !g_triadorMedicAbility) {
            g_triadorMedicAbility = InstantiateAndRunAbility(bpComp, supremo::kBpMedic, g_fnMedicActivate, true);
        }
        LogLine("[TriadorEnh] Activated (Overheal=%d, ContinuousHeal=%d, Ability=0x%llX, Refreshed=%d)",
            g_cfg.triadorGrantGladiadorOverheal ? 1 : 0,
            g_cfg.triadorContinuousAreaHeal ? 1 : 0,
            static_cast<unsigned long long>(g_triadorMedicAbility),
            wasActive ? 1 : 0);
    }
}

void __fastcall Detour_TryStartSuper(uintptr_t bpComp) {
    uint8_t isActive = 0;
    hook::SafeRead(bpComp + kOff_Bp_SuperActive, isActive);
    const double now = NowSeconds();
    const double elapsed = now - g_superStartSec;

    if (isActive != 0 &&
        g_cfg.enableManualCancelOnSecondPress &&
        g_cancelTriggerGuard == 0 &&
        !IsManualCancelProtected(now) &&
        elapsed >= static_cast<double>(g_cfg.manualCancelDebounceSeconds))
    {
        PerformManualCancel(bpComp);
        return;
    }

    g_origTryStartSuper(bpComp);
}

void __fastcall Detour_BackpackUpdate(uintptr_t bpComp, float dt) {
    PollRetiredAbilities();

    if (bpComp != g_activeBpComp) {
        if (g_activeBpComp != 0) {
            LogLine("[Lifecycle] bpComp changed (0x%llX -> 0x%llX) -> retiring aux abilities & resetting transient state",
                static_cast<unsigned long long>(g_activeBpComp),
                static_cast<unsigned long long>(bpComp));
            if (g_medicEmpAbility) {
                RetireOrDestroyAbility(g_medicEmpAbility, kOff_Emp_PendingWavePtr);
                g_medicEmpAbility = 0;
            }
            if (g_medicFirebombAbility) {
                RetireOrDestroyAbility(g_medicFirebombAbility, kOff_Firebomb_PendingWavePtr);
                g_medicFirebombAbility = 0;
            }
            if (g_triadorMedicAbility) {
                DestroyAbilityInstance(g_triadorMedicAbility);
                g_triadorMedicAbility = 0;
            }
            g_medicAuxUntilSec = 0.0;
            g_nextEmpPulseSec = 0.0;
            g_empPulseEndSec = 0.0;
            g_medicSalvo = supremo::MedicSalvoState{};
            g_wpnEntBeforeEquip = 0;
            ResetActiveArtilleryState();
            g_tempWpnCleanupAtSec = 0.0;
            g_addedTempExtWpn = false;
            g_addedTempFanWpn = false;
            g_prevSuperActive = false;
            g_playerCounters = 0;
        }
        g_activeBpComp = bpComp;
        RefreshPlayerCountersFromBackpack(bpComp);
    } else if (g_playerCounters == 0) {
        RefreshPlayerCountersFromBackpack(bpComp);
    }
    CheckIniHotReload();

    uint64_t equippedId = 0;
    hook::SafeRead(bpComp + kOff_Bp_DbRef, equippedId);
    uint8_t isActiveByte = 0;
    hook::SafeRead(bpComp + kOff_Bp_SuperActive, isActiveByte);
    const bool superActive = (isActiveByte != 0);
    const double now = NowSeconds();

    // 1. Track Super active -> inactive transitions (clean up Triador/Medic aux abilities & temp weapons)
    if (g_prevSuperActive && !superActive) {
        CleanupTriadorMedicAbility(bpComp);
        CleanupMedicAuxAbilities(bpComp);
        CleanupTempBackpackWeapons(bpComp);
    }
    g_prevSuperActive = superActive;

    // 1b. Drive live Medic auxiliary abilities (EMP throttled at 0.25s + Firebomb only while active)
    if (g_medicEmpAbility || g_medicFirebombAbility) {
        if (now < g_medicAuxUntilSec) {
            if (g_medicEmpAbility && g_fnEmpUpdate && now >= g_nextEmpPulseSec && now < g_empPulseEndSec) {
                g_nextEmpPulseSec = now + 0.25;
                ScopedBackpackDbRefSwap swap(bpComp, supremo::kBpVolta);
                if (swap.active) g_fnEmpUpdate(g_medicEmpAbility, dt, bpComp);
            }
            if (g_medicFirebombAbility && g_fnFirebombUpdate) {
                int32_t rayId = -1;
                if (hook::SafeRead(g_medicFirebombAbility + 0x9C, rayId) && rayId != -1) {
                    ScopedBackpackDbRefSwap swap(bpComp, supremo::kBpFurioso);
                    if (swap.active) g_fnFirebombUpdate(g_medicFirebombAbility, dt, bpComp);
                }
            }
        } else {
            CleanupMedicAuxAbilities(bpComp);
            LogLine("[MedicCombo] Aux abilities (EMP/Firebomb) finished and cleaned up");
        }
    }

    // 2. Manual cancel check on second Supremo key press (or controller LB+RB)
    const int watchVk = (g_cfg.manualCancelKeyOverride != 0)
        ? g_cfg.manualCancelKeyOverride
        : (g_remappedSuperVk != 0 ? g_remappedSuperVk : (g_detectedSuperVk != 0 ? g_detectedSuperVk : 0x5A));
    const bool keyNowDown = IsGameWindowForeground() && ((GetAsyncKeyState(watchVk) & 0x8000) != 0);
    const bool padNowDown = IsGameWindowForeground() && IsGamepadCancelComboHeld();
    const bool animProtected = IsManualCancelProtected(now);

    if (superActive && ((keyNowDown && !g_prevCancelKeyDown) || (padNowDown && !g_prevGamepadComboDown)) && animProtected) {
        LogLine("[ManualCancel] Key/pad edge ignored (protected: elapsed=%.2fs, salvoStage=%u, animLeft=%.2fs)",
            now - g_superStartSec,
            static_cast<unsigned>(g_medicSalvo.stage),
            std::max(0.0, g_animProtectUntilSec - now));
    }

    const bool doCancel = supremo::ShouldTriggerManualCancel(
        g_cfg, superActive, now - g_superStartSec,
        keyNowDown, g_prevCancelKeyDown, padNowDown, g_prevGamepadComboDown,
        animProtected);

    g_prevCancelKeyDown    = keyNowDown;
    g_prevGamepadComboDown = padNowDown;

    if (doCancel) {
        PerformManualCancel(bpComp);
    } else if (superActive && equippedId == supremo::kBpTriada && g_triadorMedicAbility && g_fnMedicUpdate) {
        // 3. Drive continuous Medic AreaHeal (40 HP/s + fire extinguish) while Triador is active
        ScopedBackpackDbRefSwap swap(bpComp, supremo::kBpMedic);
        if (swap.active) {
            g_fnMedicUpdate(g_triadorMedicAbility, dt, bpComp);
        }
    }

    // 4. Drive live artillery burst & staged Exterminador rockets -> Fantasma poison salvo state machine for Medic
    DriveActiveArtilleryBurst(bpComp, dt, now);

    if (g_medicSalvo.stage != supremo::MedicSalvoStage::Idle) {
        const auto prevStage = g_medicSalvo.stage;
        const bool isExtStage = (g_medicSalvo.stage == supremo::MedicSalvoStage::WaitExterminadorWeapon);
        const uint64_t targetBp = isExtStage ? supremo::kBpExterminador : supremo::kBpFantasma;
        const uintptr_t curWpnEnt = GetEquippedBackpackWeaponEntity(bpComp);
        const bool waitSlot =
            (g_medicSalvo.stage == supremo::MedicSalvoStage::WaitExterminadorWeapon ||
             g_medicSalvo.stage == supremo::MedicSalvoStage::WaitFantasmaWeapon);
        const bool newWpnPresent = waitSlot && curWpnEnt != 0 &&
            (g_wpnEntBeforeEquip == 0 || curWpnEnt != g_wpnEntBeforeEquip);
        const bool wpnReady = newWpnPresent && PumpAndCheckArtilleryReady(curWpnEnt, isExtStage, now);

        double effectiveDelay = static_cast<double>(g_cfg.medicExterminadorBurstSeconds);
        if (g_medicSalvo.stage == supremo::MedicSalvoStage::DelayBeforeFantasma) {
            if (g_activeArtStrat != 0) {
                effectiveDelay = std::max<double>(effectiveDelay, 2.8);
            } else {
                effectiveDelay = 0.25;
            }
        }

        const supremo::SalvoAction act = supremo::AdvanceMedicSalvo(
            g_medicSalvo, now, wpnReady, effectiveDelay);
        switch (act) {
        case supremo::SalvoAction::CallAddAndEquipExterminador:
            g_wpnEntBeforeEquip = curWpnEnt;
            g_wpnFirstSeenSec = 0.0;
            g_calledMortarInitForStrat = 0;
            LogLine("[MedicSalvo] Stage=EquipExterminador curWpnEnt=0x%llX",
                static_cast<unsigned long long>(curWpnEnt));
            AddAndEquipBackpackWeapon(bpComp, supremo::kWpnArtilleryStrike);
            break;
        case supremo::SalvoAction::FireArtilleryNow:
            LogLine("[MedicSalvo] FireArtilleryNow targetBp=%llu curWpnEnt=0x%llX (isExt=%d, wpnReady=%d)",
                static_cast<unsigned long long>(targetBp),
                static_cast<unsigned long long>(curWpnEnt),
                isExtStage ? 1 : 0, wpnReady ? 1 : 0);
            g_wpnFirstSeenSec = 0.0;
            g_calledMortarInitForStrat = 0;
            PrepareArtilleryWeaponBeforeFire(bpComp, curWpnEnt, isExtStage);
            InstantiateAndRunAbility(bpComp, targetBp, g_fnArtilleryActivate, false);
            LogAndTrackPostFire(curWpnEnt, isExtStage, now);
            g_wpnEntBeforeEquip = 0;
            if (!isExtStage) {
                g_tempWpnCleanupAtSec = now + 3.2;
            }
            break;
        case supremo::SalvoAction::CallAddAndEquipFantasma:
            g_wpnEntBeforeEquip = curWpnEnt;
            g_wpnFirstSeenSec = 0.0;
            g_calledMortarInitForStrat = 0;
            g_activeArtStrat = 0;
            g_activeArtWpnEnt = 0;
            LogLine("[MedicSalvo] Stage=EquipFantasma curWpnEnt=0x%llX (fromPrevStage=%u)",
                static_cast<unsigned long long>(curWpnEnt), static_cast<unsigned>(prevStage));
            if (g_addedTempExtWpn) {
                RemoveSingleTempBackpackWeapon(bpComp, supremo::kWpnArtilleryStrike);
                g_addedTempExtWpn = false;
            }
            AddAndEquipBackpackWeapon(bpComp, supremo::kWpnPoisonStrike);
            break;
        case supremo::SalvoAction::RestoreBackpackAndFinish:
            LogLine("[MedicSalvo] RestoreBackpackAndFinish (fromPrevStage=%u, curWpnEnt=0x%llX)",
                static_cast<unsigned>(prevStage), static_cast<unsigned long long>(curWpnEnt));
            g_wpnFirstSeenSec = 0.0;
            g_calledMortarInitForStrat = 0;
            g_wpnEntBeforeEquip = 0;
            g_tempWpnCleanupAtSec = now + 0.5;
            break;
        case supremo::SalvoAction::None:
            break;
        }
    }

    if (g_medicSalvo.stage == supremo::MedicSalvoStage::Idle &&
        g_tempWpnCleanupAtSec > 0.0 &&
        ((g_activeArtStrat == 0 && now >= g_tempWpnCleanupAtSec) || now >= (g_tempWpnCleanupAtSec + 3.0)))
    {
        CleanupTempBackpackWeapons(bpComp);
    }

    g_origBackpackUpdate(bpComp, dt);
}

bool __fastcall Detour_CanWaitForRevive(
    uintptr_t reviveSvc,
    const uintptr_t* targetHandle,
    uint8_t isSuicide,
    const uintptr_t* stimInfo)
{
    g_reviveService = reviveSvc;
    SyncReviveServiceLiveValues(reviveSvc);

    const bool vanillaCan = g_origCanWaitForRevive(reviveSvc, targetHandle, isSuicide, stimInfo);
    if (vanillaCan || !g_cfg.enablePriorityOverride || !targetHandle) {
        return vanillaCan;
    }

    uintptr_t wrapper = 0;
    if (!hook::SafeRead(reinterpret_cast<uintptr_t>(targetHandle), wrapper) || !wrapper) {
        return false;
    }
    if (!hook::IsReadableMemory(wrapper, 0x10)) {
        return false;
    }
    uintptr_t entity = 0;
    if (!hook::SafeRead(wrapper + 0x08, entity) || !entity || !hook::IsReadableMemory(entity, 0xD0)) {
        return false;
    }
    if (!g_fnHasBonusFlag || !g_fnIsSuperReady || !g_fnGetPawn) {
        return false;
    }

    const uintptr_t pawn = g_fnGetPawn(targetHandle);
    if (!pawn || !hook::IsReadableMemory(pawn + 0x18, sizeof(uintptr_t))) {
        return false;
    }
    const bool hasSelfRevive = g_fnHasBonusFlag(pawn + 0x18, kBonusAttr_AllowSelfRevive);
    const bool superReady    = g_fnIsSuperReady(targetHandle);
    if (!hasSelfRevive || !superReady) {
        return false;
    }

    const uintptr_t counters = g_fnGetCounters ? g_fnGetCounters(targetHandle) : 0;
    bool isAlreadyDead = false;
    if (counters && hook::IsReadableMemory(counters, sizeof(uintptr_t))) {
        uintptr_t vtable = 0;
        uintptr_t getLifeAddr = 0;
        if (hook::SafeRead(counters, vtable) && hook::SafeRead(vtable + 0x138, getLifeAddr) && getLifeAddr) {
            using PFN_GetLifeState = uint32_t(__fastcall*)(uintptr_t);
            isAlreadyDead = (reinterpret_cast<PFN_GetLifeState>(getLifeAddr)(counters) == 2);
        }
    }

    uint32_t stimHash = 0;
    if (stimInfo) {
        hook::SafeRead(reinterpret_cast<uintptr_t>(stimInfo), stimHash);
    }

    uint32_t fall2Hash = 0, fire1Hash = 0, fire2Hash = 0, drownHash = 0;
    hook::SafeRead(g_gameBase + kRva_Global_Fall2, fall2Hash);
    hook::SafeRead(g_gameBase + kRva_Global_Fire1, fire1Hash);
    hook::SafeRead(g_gameBase + kRva_Global_Fire2, fire2Hash);
    hook::SafeRead(g_gameBase + kRva_Global_Drown, drownHash);

    const bool inVehicle = (pawn && g_fnGetPawnVehicle) ? (g_fnGetPawnVehicle(pawn) != 0) : false;
    const bool swimming  = (pawn && g_fnIsPawnSwimming) ? (g_fnIsPawnSwimming(pawn) != 0) : false;

    const supremo::ReviveStimCause cause = supremo::ClassifyFatalContext(
        stimHash, isSuicide, inVehicle, swimming, false, false,
        fall2Hash, fire1Hash, fire2Hash, drownHash);

    const bool allowOverride = supremo::ShouldOverrideReviveForSelfRevive(
        g_cfg, hasSelfRevive, superReady, pawn != 0, isAlreadyDead, cause);

    if (allowOverride) {
        LogLine("[SelfRevivePriority] Overrode fatal skip -> WaitingForRevive (cause=%u, stim=0x%08X, suicide=%u, veh=%d, swim=%d)",
            static_cast<unsigned>(cause), stimHash, static_cast<unsigned>(isSuicide), inVehicle ? 1 : 0, swimming ? 1 : 0);
    }
    return allowOverride;
}

void __fastcall Detour_ManageDeathOrDown(uintptr_t countersComp, uintptr_t stimInfo, uint64_t a3, uint64_t a4) {
    if (g_activeBpComp) {
        RefreshPlayerCountersFromBackpack(g_activeBpComp);
    }
    const bool isLocalPlayer = (countersComp != 0 && g_playerCounters != 0 && countersComp == g_playerCounters);

    // Intercept vehicle / in-vehicle instant death stim flag (+0x68 == 0x32) when Self-Revive is ready
    uint32_t savedStimType = 0;
    bool patchedVehicleStim = false;
    if (isLocalPlayer && g_cfg.enablePriorityOverride && g_cfg.overrideVehicle && stimInfo && hook::IsReadableMemory(stimInfo + 0x68, 4)) {
        hook::SafeRead(stimInfo + 0x68, savedStimType);
        uint32_t stimHash = 0;
        hook::SafeRead(stimInfo, stimHash);
        if (savedStimType == 0x32 && !supremo::IsAlwaysFatalStimHash(stimHash) && g_activeBpComp) {
            uintptr_t ent = 0;
            uintptr_t handle = GetLocalEntityHandle(g_activeBpComp, &ent);
            uintptr_t pawn = (handle && g_fnGetPawn)
                ? g_fnGetPawn(reinterpret_cast<const uintptr_t*>(handle))
                : 0;
            if (handle && pawn && hook::IsReadableMemory(pawn + 0x18, sizeof(uintptr_t)) &&
                g_fnHasBonusFlag && g_fnIsSuperReady &&
                g_fnHasBonusFlag(pawn + 0x18, kBonusAttr_AllowSelfRevive) &&
                g_fnIsSuperReady(reinterpret_cast<const uintptr_t*>(handle)))
            {
                hook::SafeWrite<uint32_t>(stimInfo + 0x68, 0);
                patchedVehicleStim = true;
                LogLine("[SelfRevivePriority] Cleared stim+0x68 (0x32 Vehicle bypass) for Self-Revive");
            }
        }
    }

    g_origManageDeathOrDown(countersComp, stimInfo, a3, a4);

    if (patchedVehicleStim) {
        hook::SafeWrite<uint32_t>(stimInfo + 0x68, savedStimType);
    }

    if (isLocalPlayer && hook::IsReadableMemory(countersComp, sizeof(uintptr_t))) {
        uintptr_t vtable = 0;
        uintptr_t getLifeAddr = 0;
        if (hook::SafeRead(countersComp, vtable) && hook::SafeRead(vtable + 0x138, getLifeAddr) && getLifeAddr) {
            using PFN_GetLifeState = uint32_t(__fastcall*)(uintptr_t);
            const uint32_t lifeState = reinterpret_cast<PFN_GetLifeState>(getLifeAddr)(countersComp);
            if (lifeState == 1) { // Downed / WaitingForRevive
                if (g_cfg.downedInvulSeconds > 0.0f) {
                    g_downedInvulUntilSec = NowSeconds() + static_cast<double>(g_cfg.downedInvulSeconds);
                }
                if (g_cfg.autoExtinguishFireWhenDowned && g_activeBpComp) {
                    TriggerInstantExtinguish(g_activeBpComp);
                }
                LogLine("[SelfRevivePriority] Player entered Downed state -> %.1fs downed invul armed", g_cfg.downedInvulSeconds);
            }
        }
    }
}

float __fastcall Detour_HandleDamageStim(uintptr_t countersComp, uintptr_t stimInfo, uint8_t bBypassInvul, float a4) {
    if (countersComp && countersComp == g_playerCounters) {
        const double now = NowSeconds();
        if (now < g_downedInvulUntilSec || now < g_selfDamageImmuneUntilSec) {
            uint32_t stimHash = 0;
            if (stimInfo) {
                hook::SafeRead(stimInfo, stimHash);
            }
            if (!supremo::IsAlwaysFatalStimHash(stimHash)) {
                return 0.0f;
            }
        }
    }
    return g_origHandleDamageStim(countersComp, stimInfo, bBypassInvul, a4);
}

// ============================================================================
// Helper Verification & Hook Installation
// ============================================================================

bool VerifyHelperSig(const char* name, uintptr_t rva, const uint8_t* expected, size_t len) {
    if (!hook::VerifyBytes(g_gameBase + rva, expected, len)) {
        LogLine("[ERROR] Helper signature mismatch for %s at RVA 0x%llX", name, static_cast<unsigned long long>(rva));
        return false;
    }
    return true;
}

bool InstallAllHooks() {
    g_gameBase = reinterpret_cast<uintptr_t>(GetModuleHandleW(L"FC_m64d3d12.dll"));
    if (!g_gameBase) return false;

    const bool helpersOk =
        VerifyHelperSig("StopSuper",                 kRva_StopSuper,                 kSig_StopSuper,                 sizeof(kSig_StopSuper)) &&
        VerifyHelperSig("ISuperAbility_Factory",     kRva_ISuperAbility_Factory,     kSig_ISuperAbility_Factory,     sizeof(kSig_ISuperAbility_Factory)) &&
        VerifyHelperSig("HasBonusFlag",              kRva_HasBonusFlag,              kSig_HasBonusFlag,              sizeof(kSig_HasBonusFlag)) &&
        VerifyHelperSig("IsSuperReadyForSelfRevive", kRva_IsSuperReadyForSelfRevive, kSig_IsSuperReadyForSelfRevive, sizeof(kSig_IsSuperReadyForSelfRevive)) &&
        VerifyHelperSig("GetBackpackWeapon",         kRva_GetBackpackWeapon,         kSig_GetBackpackWeapon,         sizeof(kSig_GetBackpackWeapon)) &&
        VerifyHelperSig("GetAbilityRadius",          kRva_GetAbilityRadius,          kSig_GetAbilityRadius,          sizeof(kSig_GetAbilityRadius)) &&
        VerifyHelperSig("DbRefLookup",               kRva_DbRefLookup,               kSig_DbRefLookup,               sizeof(kSig_DbRefLookup)) &&
        VerifyHelperSig("GetWpnCompFast",            kRva_GetWpnCompFast,            kSig_GetWpnCompFast,            sizeof(kSig_GetWpnCompFast)) &&
        VerifyHelperSig("GetWpnCompType",            kRva_GetWpnCompType,            kSig_GetWpnCompType,            sizeof(kSig_GetWpnCompType)) &&
        VerifyHelperSig("GetEntityCompSlow",         kRva_GetEntityCompSlow,         kSig_GetEntityCompSlow,         sizeof(kSig_GetEntityCompSlow)) &&
        VerifyHelperSig("GetMagCapacity",            kRva_GetMagCapacity,            kSig_GetMagCapacity,            sizeof(kSig_GetMagCapacity)) &&
        VerifyHelperSig("SetAmmoInClip",             kRva_SetAmmoInClip,             kSig_SetAmmoInClip,             sizeof(kSig_SetAmmoInClip)) &&
        VerifyHelperSig("CastArtilleryStrat",        kRva_CastArtilleryStrat,        kSig_CastArtilleryStrat,        sizeof(kSig_CastArtilleryStrat)) &&
        VerifyHelperSig("CollectArtilleryTargets",   kRva_CollectArtilleryTargets,   kSig_CollectArtilleryTargets,   sizeof(kSig_CollectArtilleryTargets)) &&
        VerifyHelperSig("SetArtilleryTargets",       kRva_SetArtilleryTargets,       kSig_SetArtilleryTargets,       sizeof(kSig_SetArtilleryTargets)) &&
        VerifyHelperSig("FreeTargetVec",             kRva_FreeTargetVec,             kSig_FreeTargetVec,             sizeof(kSig_FreeTargetVec)) &&
        VerifyHelperSig("GetWeaponHolder",           kRva_GetWeaponHolder,           kSig_GetWeaponHolder,           sizeof(kSig_GetWeaponHolder)) &&
        VerifyHelperSig("PoolUpdate",                kRva_PoolUpdate,                kSig_PoolUpdate,                sizeof(kSig_PoolUpdate)) &&
        VerifyHelperSig("Mortar_v48",                kRva_Mortar_v48,                kSig_Mortar_v48,                sizeof(kSig_Mortar_v48)) &&
        VerifyHelperSig("Mortar_v50",                kRva_Mortar_v50,                kSig_Mortar_v50,                sizeof(kSig_Mortar_v50)) &&
        VerifyHelperSig("GetPawn",                   kRva_GetPawn,                   kSig_GetPawn,                   sizeof(kSig_GetPawn)) &&
        VerifyHelperSig("GetCounters",               kRva_GetCounters,               kSig_GetCounters,               sizeof(kSig_GetCounters)) &&
        VerifyHelperSig("Adrenaline_v12",            kRva_Adrenaline_v12,            kSig_Adrenaline_v12,            sizeof(kSig_Adrenaline_v12)) &&
        VerifyHelperSig("Base_v10",                  kRva_Base_v10,                  kSig_Base_v10,                  sizeof(kSig_Base_v10)) &&
        VerifyHelperSig("EMP_v9",                    kRva_EMP_v9,                    kSig_EMP_v9,                    sizeof(kSig_EMP_v9)) &&
        VerifyHelperSig("EMP_v12",                   kRva_EMP_v12,                   kSig_EMP_v12,                   sizeof(kSig_EMP_v12)) &&
        VerifyHelperSig("EMP_v13",                   kRva_EMP_v13,                   kSig_EMP_v13,                   sizeof(kSig_EMP_v13)) &&
        VerifyHelperSig("EMP_v4",                    kRva_EMP_v4,                    kSig_EMP_v4,                    sizeof(kSig_EMP_v4)) &&
        VerifyHelperSig("Firebomb_v12",              kRva_Firebomb_v12,              kSig_Firebomb_v12,              sizeof(kSig_Firebomb_v12)) &&
        VerifyHelperSig("Firebomb_v13",              kRva_Firebomb_v13,              kSig_Firebomb_v13,              sizeof(kSig_Firebomb_v13)) &&
        VerifyHelperSig("Firebomb_v4",               kRva_Firebomb_v4,               kSig_Firebomb_v4,               sizeof(kSig_Firebomb_v4)) &&
        VerifyHelperSig("Artillery_v12",             kRva_Artillery_v12,             kSig_Artillery_v12,             sizeof(kSig_Artillery_v12)) &&
        VerifyHelperSig("Medic_v12",                 kRva_Medic_v12,                 kSig_Medic_v12,                 sizeof(kSig_Medic_v12)) &&
        VerifyHelperSig("Medic_v13",                 kRva_Medic_v13,                 kSig_Medic_v13,                 sizeof(kSig_Medic_v13)) &&
        VerifyHelperSig("Medic_v4",                  kRva_Medic_v4,                  kSig_Medic_v4,                  sizeof(kSig_Medic_v4));

    if (!helpersOk) {
        return false;
    }

    g_fnStopSuper          = reinterpret_cast<PFN_StopSuper>(g_gameBase + kRva_StopSuper);
    g_fnFactory            = reinterpret_cast<PFN_Factory>(g_gameBase + kRva_ISuperAbility_Factory);
    g_fnHasBonusFlag       = reinterpret_cast<PFN_HasBonusFlag>(g_gameBase + kRva_HasBonusFlag);
    g_fnIsSuperReady       = reinterpret_cast<PFN_IsSuperReady>(g_gameBase + kRva_IsSuperReadyForSelfRevive);
    g_fnGetBackpackWeapon  = reinterpret_cast<PFN_GetBackpackWeapon>(g_gameBase + kRva_GetBackpackWeapon);
    g_fnGetAbilityRadius   = reinterpret_cast<PFN_GetAbilityRadius>(g_gameBase + kRva_GetAbilityRadius);
    g_fnGetInventory       = reinterpret_cast<PFN_GetInventoryFromBp>(g_gameBase + kRva_GetInventoryFromBackpack);
    g_fnGetPawn            = reinterpret_cast<PFN_GetPawn>(g_gameBase + kRva_GetPawn);
    g_fnGetCounters        = reinterpret_cast<PFN_GetCounters>(g_gameBase + kRva_GetCounters);
    g_fnGetPawnVehicle     = reinterpret_cast<PFN_GetPawnVehicle>(g_gameBase + kRva_GetPawnVehicle);
    g_fnIsPawnSwimming     = reinterpret_cast<PFN_IsPawnSwimming>(g_gameBase + kRva_IsPawnSwimming);
    g_fnDbRefLookup            = reinterpret_cast<PFN_DbRefLookup>(g_gameBase + kRva_DbRefLookup);
    g_fnGetWpnCompFast         = reinterpret_cast<PFN_GetWpnCompFast>(g_gameBase + kRva_GetWpnCompFast);
    g_fnGetWpnCompType         = reinterpret_cast<PFN_GetWpnCompType>(g_gameBase + kRva_GetWpnCompType);
    g_fnGetEntityCompSlow      = reinterpret_cast<PFN_GetEntityCompSlow>(g_gameBase + kRva_GetEntityCompSlow);
    g_fnGetMagCapacity         = reinterpret_cast<PFN_GetMagCapacity>(g_gameBase + kRva_GetMagCapacity);
    g_fnSetAmmoInClip          = reinterpret_cast<PFN_SetAmmoInClip>(g_gameBase + kRva_SetAmmoInClip);
    g_fnCastArtilleryStrat     = reinterpret_cast<PFN_CastArtilleryStrat>(g_gameBase + kRva_CastArtilleryStrat);
    g_fnCollectArtilleryTargets = reinterpret_cast<PFN_CollectArtilleryTargets>(g_gameBase + kRva_CollectArtilleryTargets);
    g_fnSetArtilleryTargets    = reinterpret_cast<PFN_SetArtilleryTargets>(g_gameBase + kRva_SetArtilleryTargets);
    g_fnFreeTargetVec          = reinterpret_cast<PFN_FreeTargetVec>(g_gameBase + kRva_FreeTargetVec);
    g_fnGetWeaponHolder        = reinterpret_cast<PFN_GetWeaponHolder>(g_gameBase + kRva_GetWeaponHolder);
    g_fnPoolUpdate             = reinterpret_cast<PFN_PoolUpdate>(g_gameBase + kRva_PoolUpdate);
    g_fnMortarUpdate           = reinterpret_cast<PFN_MortarUpdate>(g_gameBase + kRva_Mortar_v48);
    g_fnMortarInit             = reinterpret_cast<PFN_MortarInit>(g_gameBase + kRva_Mortar_v50);
    g_fnAdrenalineActivate = reinterpret_cast<PFN_AbilityActivate>(g_gameBase + kRva_Adrenaline_v12);
    g_fnBaseVfxStop        = reinterpret_cast<PFN_AbilityActivate>(g_gameBase + kRva_Base_v10);
    g_fnEmpVfxStart        = reinterpret_cast<PFN_AbilityActivate>(g_gameBase + kRva_EMP_v9);
    g_fnEmpActivate        = reinterpret_cast<PFN_AbilityActivate>(g_gameBase + kRva_EMP_v12);
    g_fnEmpDeactivate      = reinterpret_cast<PFN_AbilityActivate>(g_gameBase + kRva_EMP_v13);
    g_fnEmpUpdate          = reinterpret_cast<PFN_AbilityUpdate>(g_gameBase + kRva_EMP_v4);
    g_fnFirebombActivate   = reinterpret_cast<PFN_AbilityActivate>(g_gameBase + kRva_Firebomb_v12);
    g_fnFirebombDeactivate = reinterpret_cast<PFN_AbilityActivate>(g_gameBase + kRva_Firebomb_v13);
    g_fnFirebombUpdate     = reinterpret_cast<PFN_AbilityUpdate>(g_gameBase + kRva_Firebomb_v4);
    g_fnArtilleryActivate  = reinterpret_cast<PFN_AbilityActivate>(g_gameBase + kRva_Artillery_v12);
    g_fnMedicActivate      = reinterpret_cast<PFN_AbilityActivate>(g_gameBase + kRva_Medic_v12);
    g_fnMedicDeactivate    = reinterpret_cast<PFN_AbilityActivate>(g_gameBase + kRva_Medic_v13);
    g_fnMedicUpdate        = reinterpret_cast<PFN_AbilityUpdate>(g_gameBase + kRva_Medic_v4);

    char err[256]{};

    if (!hook::InstallWithRipMovRax(
            g_hkStartSuper, "StartSuper", g_gameBase + kRva_StartSuper, kPrologue_StartSuper,
            10, 0, g_gameBase + kRva_Global_InvalidDbRef,
            reinterpret_cast<void*>(&Detour_StartSuper),
            reinterpret_cast<void**>(&g_origStartSuper), err, sizeof(err))) {
        LogLine("[ERROR] Hook StartSuper failed: %s", err);
        return false;
    }

    if (!hook::InstallWithRipMovRax(
            g_hkTryStartSuper, "TryStartSuper", g_gameBase + kRva_TryStartSuper, kPrologue_TryStartSuper,
            6, 3, g_gameBase + kRva_Global_InvalidDbRef,
            reinterpret_cast<void*>(&Detour_TryStartSuper),
            reinterpret_cast<void**>(&g_origTryStartSuper), err, sizeof(err))) {
        LogLine("[ERROR] Hook TryStartSuper failed: %s", err);
        return false;
    }

    if (!hook::Install(
            g_hkBackpackUpdate, "BackpackUpdate", g_gameBase + kRva_BP_Update, kPrologue_BP_Update,
            sizeof(kPrologue_BP_Update),
            reinterpret_cast<void*>(&Detour_BackpackUpdate),
            reinterpret_cast<void**>(&g_origBackpackUpdate), err, sizeof(err))) {
        LogLine("[ERROR] Hook BackpackUpdate failed: %s", err);
        return false;
    }

    if (!hook::Install(
            g_hkCanWaitForRevive, "CanWaitForRevive", g_gameBase + kRva_CanWaitForRevive, kPrologue_CanWaitForRevive,
            sizeof(kPrologue_CanWaitForRevive),
            reinterpret_cast<void*>(&Detour_CanWaitForRevive),
            reinterpret_cast<void**>(&g_origCanWaitForRevive), err, sizeof(err))) {
        LogLine("[ERROR] Hook CanWaitForRevive failed: %s", err);
        return false;
    }

    if (!hook::Install(
            g_hkManageDeathOrDown, "ManageDeathOrDown", g_gameBase + kRva_ManageDeathOrDown, kPrologue_ManageDeathOrDown,
            sizeof(kPrologue_ManageDeathOrDown),
            reinterpret_cast<void*>(&Detour_ManageDeathOrDown),
            reinterpret_cast<void**>(&g_origManageDeathOrDown), err, sizeof(err))) {
        LogLine("[ERROR] Hook ManageDeathOrDown failed: %s", err);
        return false;
    }

    if (!hook::Install(
            g_hkHandleDamageStim, "HandleDamageStim", g_gameBase + kRva_HandleDamageStim, kPrologue_HandleDamageStim,
            sizeof(kPrologue_HandleDamageStim),
            reinterpret_cast<void*>(&Detour_HandleDamageStim),
            reinterpret_cast<void**>(&g_origHandleDamageStim), err, sizeof(err))) {
        LogLine("[ERROR] Hook HandleDamageStim failed: %s", err);
        return false;
    }

    if (!hook::Install(
            g_hkOnEnterSupremoState, "OnEnterSupremoState", g_gameBase + kRva_OnEnterSupremoState, kPrologue_OnEnterSupremoState,
            sizeof(kPrologue_OnEnterSupremoState),
            reinterpret_cast<void*>(&Detour_OnEnterSupremoState),
            reinterpret_cast<void**>(&g_origOnEnterSupremoState), err, sizeof(err))) {
        LogLine("[ERROR] Hook OnEnterSupremoState failed: %s", err);
        return false;
    }

    g_hooksInstalled = true;
    LogLine("[OK] All 7 Supremo Overhaul hooks installed cleanly (FC_m64d3d12.dll @ 0x%llX)",
        static_cast<unsigned long long>(g_gameBase));
    return true;
}

void UninstallAllHooks() {
    hook::Uninstall(g_hkOnEnterSupremoState);
    hook::Uninstall(g_hkHandleDamageStim);
    hook::Uninstall(g_hkManageDeathOrDown);
    hook::Uninstall(g_hkCanWaitForRevive);
    hook::Uninstall(g_hkBackpackUpdate);
    hook::Uninstall(g_hkTryStartSuper);
    hook::Uninstall(g_hkStartSuper);
    g_hooksInstalled = false;
}

DWORD WINAPI InitWorkerProc(LPVOID) {
    InitPaths();
    g_cfg = supremo::LoadConfigFromIni(g_iniPath);

    if (g_cfg.enableLog && !g_logPath.empty()) {
        FILE* f = _wfopen(g_logPath.c_str(), L"w");
        if (f) std::fclose(f);
    }

    LogLine("========================================================");
    LogLine("FC6 Supremo Overhaul Native v1.0 initialized");
    RefreshRemappedSuperKey();
    LogLine("Config: HotReloadKey=0x%X, AnimGuard=%d, MedicCombo=%d, EarlyLaunch=%d, BurstDelay=%.2fs, TriadorEnh=%d, PriorityRevive=%d, DownedInvul=%.1fs, PostReviveInvul=%.1fs",
        g_cfg.hotReloadKey,
        g_cfg.protectManualCancelDuringAnim ? 1 : 0,
        g_cfg.enableMedicCombo ? 1 : 0,
        g_cfg.medicEarlyLaunchOnAnimStart ? 1 : 0,
        g_cfg.medicExterminadorBurstSeconds,
        g_cfg.enableTriadorEnhancement ? 1 : 0,
        g_cfg.enablePriorityOverride ? 1 : 0,
        g_cfg.downedInvulSeconds,
        g_cfg.postReviveInvulSeconds);

    // Wait up to 30 seconds for FC_m64d3d12.dll when loaded early by version.dll
    HMODULE hGame = nullptr;
    for (int i = 0; i < 600 && !g_shuttingDown.load(); ++i) {
        hGame = GetModuleHandleW(L"FC_m64d3d12.dll");
        if (hGame) break;
        Sleep(50);
    }

    if (!hGame) {
        LogLine("[INFO] FC_m64d3d12.dll not loaded in this process (standalone/test host) -> hooks skipped cleanly.");
        return 0;
    }

    // Small settle wait so initial IAT/section setup in game DLL completes
    Sleep(200);
    if (!InstallAllHooks()) {
        LogLine("[ERROR] Hook installation aborted; uninstalling partial hooks.");
        UninstallAllHooks();
        return 1;
    }
    return 0;
}

} // namespace

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID) {
    if (fdwReason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hinstDLL);
        g_selfModule = hinstDLL;

        HMODULE hPinned = nullptr;
        GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
            reinterpret_cast<LPCWSTR>(&InitWorkerProc),
            &hPinned);

        HANDLE hThread = CreateThread(nullptr, 0, InitWorkerProc, nullptr, 0, nullptr);
        if (hThread) {
            CloseHandle(hThread);
        }
    } else if (fdwReason == DLL_PROCESS_DETACH) {
        g_shuttingDown = true;
        if (g_hooksInstalled.load()) {
            UninstallAllHooks();
        }
    }
    return TRUE;
}

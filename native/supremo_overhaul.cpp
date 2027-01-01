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
#include "symbol_resolver.h"
#include "fc6_signatures.h"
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
constexpr uintptr_t kRva_OnNetReplicatedSuperState = 0x2542e40;
constexpr uintptr_t kRva_OnEnterSupremoState = 0x29dcfe0;
constexpr uintptr_t kRva_BP_Update         = 0x2580d20;
constexpr uintptr_t kRva_CanWaitForRevive  = 0x1bb7460;
constexpr uintptr_t kRva_ManageDeathOrDown = 0x171abd0;
constexpr uintptr_t kRva_HandleDamageStim  = 0x1708570;
constexpr uintptr_t kRva_IsTargetInDeepWaterOrSwimming = 0x1beffd0;
constexpr uintptr_t kRva_CanTriggerSuper               = 0x24e6380;
constexpr uintptr_t kRva_SetIsDead                     = 0x1760c20;
constexpr uintptr_t kRva_ApplyDamage                   = 0x16b3e90;
constexpr uintptr_t kRva_HunterVision_v13              = 0x25d6010;
constexpr uintptr_t kRva_CRpgGearGrid_InitOrReconcile  = 0x2573e50;
constexpr uintptr_t kRva_CRpgGearGrid_ValidateGridDesc = 0x2535540;
constexpr uintptr_t kRva_CRpgInventoryItem_Unpack      = 0x24f0800;
constexpr uintptr_t kRva_CRpgGearGrid_ClearColumn      = 0x24e8370;

constexpr uintptr_t kRva_Global_InvalidDbRef     = 0x6b5f648;
constexpr uintptr_t kRva_Global_InvalidEntHandle = 0x6842228;
constexpr uintptr_t kRva_Global_ReviveService    = 0x6d79f68;
constexpr uintptr_t kRva_Global_ParticleMgr      = 0x69d41c0;
constexpr uintptr_t kRva_Global_LocalPlayerMgr   = 0x69c6668;
constexpr uintptr_t kRva_Global_PlayerService    = 0x6b6df70;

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
constexpr uintptr_t kRva_ExtinguishFire           = 0x1725870;
constexpr uintptr_t kRva_RequestRevive            = 0x1bf61d0;
constexpr uintptr_t kRva_PushTriggerFloat         = 0x12911f0;
constexpr uintptr_t kRva_PushTriggerBool          = 0x1291290;
constexpr uintptr_t kRva_ClearTrigger             = 0x129ac60;
constexpr uintptr_t kRva_HasTrigger               = 0x12b80a0;
constexpr uintptr_t kRva_IsActionAllowed          = 0x1297220;
constexpr uintptr_t kRva_IsInState                = 0x12b70b0;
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
constexpr uintptr_t kRva_Artillery_VFXStop        = 0x2846f70;
constexpr uintptr_t kRva_FindLocalPlayerByEntId   = 0x11cb6d0;
constexpr uintptr_t kRva_IsPlayerLocal            = 0x44d6bd0;
constexpr uintptr_t kRva_CNetObjectRef_IsValid    = 0x32f2c0;
constexpr uintptr_t kRva_IsValidItemDescriptorRef = 0x13768f0;
constexpr uintptr_t kRva_IsLocalPlayerHandle      = 0x2465200;
constexpr uintptr_t kRva_GetHunterVisionWpnItemId = 0x25c2dc0;
constexpr uintptr_t kRva_GetWpnCompByItemId       = 0x234bd10;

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
const uint8_t kPrologue_OnNetReplicatedSuperState[16] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C,
    0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57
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
const uint8_t kPrologue_IsTargetInDeepWaterOrSwimming[15] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74,
    0x24, 0x18, 0x57, 0x48, 0x83, 0xEC, 0x60
};
const uint8_t kPrologue_CanTriggerSuper[17] = {
    0x40, 0x53, 0x57, 0x48, 0x83, 0xEC, 0x38, 0x48,
    0x8B, 0x05, 0xBA, 0x92, 0x67, 0x04, 0x48, 0x8B,
    0xD9
};
const uint8_t kPrologue_SetIsDead[19] = {
    0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41,
    0x56, 0x41, 0x57, 0x48, 0x8D, 0xAC, 0x24, 0x00,
    0xFF, 0xFF, 0xFF
};
const uint8_t kPrologue_ApplyDamage[19] = {
    0x40, 0x55, 0x56, 0x48, 0x81, 0xEC, 0x28, 0x01,
    0x00, 0x00, 0x44, 0x0F, 0x29, 0x84, 0x24, 0xE0,
    0x00, 0x00, 0x00
};
const uint8_t kPrologue_HunterVision_v13[20] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C,
    0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x48,
    0x89, 0x7C, 0x24, 0x20
};
const uint8_t kSig_CRpgGearGrid_InitOrReconcile[16] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x4C, 0x89, 0x4C,
    0x24, 0x20, 0x48, 0x89, 0x54, 0x24, 0x10, 0x55
};
const uint8_t kPrologue_CRpgGearGrid_ValidateGridDesc[24] = {
    0x48, 0x89, 0x5C, 0x24, 0x18, 0x55, 0x56, 0x57,
    0x41, 0x56, 0x41, 0x57, 0x48, 0x8D, 0x6C, 0x24,
    0xC9, 0x48, 0x81, 0xEC, 0xC0, 0x00, 0x00, 0x00
};
const uint8_t kPrologue_CRpgInventoryItem_Unpack[19] = {
    0x48, 0x89, 0x5C, 0x24, 0x18, 0x55, 0x56, 0x57,
    0x41, 0x56, 0x41, 0x57, 0x48, 0x81, 0xEC, 0x90,
    0x00, 0x00, 0x00
};
const uint8_t kSig_CRpgGearGrid_ClearColumn[16] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C,
    0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57
};

// Helper entry 12-byte signatures
const uint8_t kSig_IsPawnSwimming[12]              = { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0x41, 0x08, 0x48, 0x8B };
const uint8_t kSig_ExtinguishFire[12]              = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B };
const uint8_t kSig_RequestRevive[12]               = { 0x48, 0x89, 0x5C, 0x24, 0x10, 0x55, 0x56, 0x41, 0x56, 0x48, 0x83, 0xEC };
const uint8_t kSig_PushTriggerFloat[12]            = { 0x89, 0x54, 0x24, 0x10, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x4C, 0x8B, 0x81 };
const uint8_t kSig_PushTriggerBool[12]             = { 0x89, 0x54, 0x24, 0x10, 0x48, 0x83, 0xEC, 0x28, 0x4C, 0x8D, 0x89, 0x00 };
const uint8_t kSig_ClearTrigger[12]                = { 0x48, 0x83, 0xEC, 0x58, 0x4C, 0x8D, 0x89, 0x00, 0x01, 0x00, 0x00, 0x44 };
const uint8_t kSig_HasTrigger[12]                  = { 0x48, 0x8B, 0x81, 0x00, 0x01, 0x00, 0x00, 0x4C, 0x8B, 0x89, 0x08, 0x01 };
const uint8_t kSig_IsActionAllowed[12]             = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89 };
const uint8_t kSig_IsInState[12]                   = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48 };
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
const uint8_t kSig_Artillery_VFXStop[12]         = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89 };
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
const uint8_t kSig_FindLocalPlayerByEntId[16]    = { 0x4C, 0x8B, 0x49, 0x40, 0xB8, 0x00, 0x00, 0x00, 0x00, 0x49, 0xC1, 0xE9, 0x20, 0x41, 0x81, 0xE1 };
const uint8_t kSig_IsPlayerLocal[16]             = { 0x48, 0x89, 0x4C, 0x24, 0x08, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x05, 0x90, 0x73, 0x69, 0x02 };
const uint8_t kSig_CNetObjectRef_IsValid[16]     = { 0x48, 0x8B, 0x01, 0x48, 0x85, 0xC0, 0x74, 0x09, 0x83, 0x78, 0x10, 0x00, 0x76, 0x03, 0xB0, 0x01 };
const uint8_t kSig_IsValidItemDescriptorRef[16]  = { 0x40, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x4C, 0x8B, 0x01, 0x48, 0x8B, 0xF9, 0x4C, 0x3B, 0x05, 0x7D };
const uint8_t kSig_IsLocalPlayerHandle[15]       = { 0x48, 0x8B, 0xD1, 0x48, 0x8B, 0x0D, 0x5E, 0x14, 0x56, 0x04, 0xE9, 0x71, 0x91, 0xD6, 0xFE };
const uint8_t kSig_GetHunterVisionWpnItemId[12]  = { 0x40, 0x55, 0x53, 0x57, 0x41, 0x54, 0x41, 0x57, 0x48, 0x8B, 0xEC, 0x48 };
const uint8_t kSig_GetWpnCompByItemId[12]        = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x3B };

// Struct offsets verified in FC_m64d3d12.dll
constexpr uintptr_t kOff_Bp_EntityWrapper       = 0x08;
constexpr uintptr_t kOff_Bp_DbRef               = 0xD8;
constexpr uintptr_t kOff_Bp_DbRefCached         = 0xE0; // CDbObjectRef cached DB ptr (1 = uncached sentinel)
constexpr uintptr_t kOff_Bp_ReadyTime           = 0xEC;
constexpr uintptr_t kOff_Bp_SuperActive         = 0xF0;
constexpr uintptr_t kOff_Bp_NetObjRef           = 0x110; // CNetObjectRef
constexpr uintptr_t kOff_Bp_SuperHandlerAbility = 0x138; // SuperHandler (+0x130)->pAbility (+0x08)
constexpr uintptr_t kOff_BpDef_PassiveGadget    = 0x6C8; // rpgbackpackdefinition.ndb PassiveGadget CDbObjectRef

constexpr uintptr_t kOff_Emp_PendingWavePtr      = 0xA8; // cleared to 0 by EMP completion callback 0x2599660
constexpr uintptr_t kOff_Firebomb_PendingWavePtr = 0xA0; // cleared to 0 by Firebomb completion callback 0x25997b0
constexpr uintptr_t kOff_Wave_Completed          = 0x49; // set to 1 by Wave_v1 (0x17acf8a); checked by Wave_dtor (0x1798270)
constexpr uintptr_t kOff_DamageInfo_StimHash     = 0x28; // ManageDeathOrDown param2 (SDamageInfo +0x28)
constexpr uintptr_t kOff_DamageStim_StimHash     = 0x78; // HandleDamageStim / SetIsDead param2 (SDamageStim +0x78)

bool IsActiveBpValidated(uintptr_t bp);

struct ScopedBackpackDbRefSwap {
    uintptr_t bpComp        = 0;
    uint64_t  origId        = 0;
    uintptr_t origCached    = 0;
    bool      fastValidated = false;
    bool      active        = false;

    ScopedBackpackDbRefSwap(uintptr_t bp, uint64_t newId) : bpComp(bp) {
        if (!bpComp) return;
        fastValidated = IsActiveBpValidated(bpComp);
        if (fastValidated) {
            std::memcpy(&origId, reinterpret_cast<const void*>(bpComp + kOff_Bp_DbRef), sizeof(origId));
            std::memcpy(&origCached, reinterpret_cast<const void*>(bpComp + kOff_Bp_DbRefCached), sizeof(origCached));
            std::memcpy(reinterpret_cast<void*>(bpComp + kOff_Bp_DbRef), &newId, sizeof(newId));
            const uintptr_t uncached = 1ULL;
            std::memcpy(reinterpret_cast<void*>(bpComp + kOff_Bp_DbRefCached), &uncached, sizeof(uncached));
            active = true;
            return;
        }
        if (!hook::SafeRead(bpComp + kOff_Bp_DbRef, origId)) return;
        if (!hook::SafeRead(bpComp + kOff_Bp_DbRefCached, origCached)) return;
        hook::SafeWrite<uint64_t>(bpComp + kOff_Bp_DbRef, newId);
        // Must reset cached DB pointer (+0xE0) to sentinel `1`, otherwise DbRefLookup (0x17c7d50)
        // returns the stale cached backpack DB record instead of resolving `newId`.
        hook::SafeWrite<uintptr_t>(bpComp + kOff_Bp_DbRefCached, 1ULL);
        active = true;
    }

    ~ScopedBackpackDbRefSwap() {
        if (!active) return;
        if (fastValidated) {
            std::memcpy(reinterpret_cast<void*>(bpComp + kOff_Bp_DbRef), &origId, sizeof(origId));
            std::memcpy(reinterpret_cast<void*>(bpComp + kOff_Bp_DbRefCached), &origCached, sizeof(origCached));
        } else {
            hook::SafeWrite<uint64_t>(bpComp + kOff_Bp_DbRef, origId);
            hook::SafeWrite<uintptr_t>(bpComp + kOff_Bp_DbRefCached, origCached);
        }
    }
};

constexpr uint32_t kBonusAttr_AllowSelfRevive = 0x1AD; // FLAG_AllowSelfRevive (429)

constexpr uint32_t kStateTag_Down             = 0x3A;
constexpr uint32_t kStateTag_DownEntering     = 0x3B;
constexpr uint32_t kStateTag_Super            = 0xF8;
constexpr uint32_t kTrigger_SelfReviveSuper   = 0x75;
constexpr uint32_t kTrigger_RevivePlayer      = 0x7A;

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
using PFN_OnNetReplicatedSuperState = void(__fastcall*)(uintptr_t bpComp, float duration, uint8_t superActive, uint8_t bStarted, float arg5);
using PFN_OnEnterSupremoState = void(__fastcall*)(uintptr_t stateObj, uintptr_t playerEntity);
using PFN_BackpackUpdate     = void(__fastcall*)(uintptr_t bpComp, float dt);
using PFN_StopSuper          = void(__fastcall*)(uintptr_t bpComp);
using PFN_CanWaitForRevive   = bool(__fastcall*)(uintptr_t reviveSvc, const uintptr_t* targetHandle, uint8_t isSuicide, const uintptr_t* stimInfo);
using PFN_ManageDeathOrDown  = void(__fastcall*)(uintptr_t countersComp, uintptr_t stimInfo, uint64_t a3, uint64_t a4);
using PFN_HandleDamageStim   = float(__fastcall*)(uintptr_t countersComp, uintptr_t stimInfo, uint8_t bBypassInvul, float a4);
using PFN_IsTargetInDeepWater = bool(__fastcall*)(uintptr_t reviveSvc, const uintptr_t* targetHandleByValue);
using PFN_CanTriggerSuper    = bool(__fastcall*)(uintptr_t bpComp);
using PFN_SetIsDead          = void(__fastcall*)(uintptr_t countersComp, uintptr_t stimInfo, uint8_t bForce);
using PFN_ApplyDamage        = void(__fastcall*)(uintptr_t countersComp, float amount, uintptr_t stimInfo);
using PFN_RequestRevive      = void(__fastcall*)(uintptr_t reviveSvc, const uintptr_t* casterHandle, const uintptr_t* targetHandle);
using PFN_PushTriggerFloat   = void(__fastcall*)(uintptr_t pawn, uint32_t triggerId, float value);
using PFN_PushTriggerBool    = void(__fastcall*)(uintptr_t pawn, uint32_t triggerId);
using PFN_ClearTrigger       = void(__fastcall*)(uintptr_t pawn, uint32_t triggerId);
using PFN_HasTrigger         = bool(__fastcall*)(uintptr_t pawn, uint32_t triggerId);
using PFN_IsActionAllowed    = bool(__fastcall*)(uintptr_t stateMachine, uint32_t permId);
using PFN_IsInState          = bool(__fastcall*)(uintptr_t stateMachine, uint32_t tagId);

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
using PFN_ExtinguishFire         = bool(__fastcall*)(uintptr_t countersComp);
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
using PFN_ArtilleryVfxStop       = void(__fastcall*)(uintptr_t artStrat);
using PFN_GetLifeState           = uint32_t(__fastcall*)(uintptr_t countersComp);
using PFN_FindLocalPlayerByEntId = uintptr_t(__fastcall*)(uintptr_t localPlayerMgr, uint64_t entityId);
using PFN_CNetObjectRef_IsValid  = bool(__fastcall*)(uintptr_t netObjRefPtr);
using PFN_IsValidItemDescRef     = bool(__fastcall*)(uintptr_t dbRefPtr);
using PFN_IsLocalPlayerHandle    = bool(__fastcall*)(uintptr_t handlePtr);
using PFN_GetHunterVisionWpnItemId = uint64_t(__fastcall*)(uintptr_t ability, uintptr_t ownerEntityHandlePtr);
using PFN_GetWpnCompByItemId       = uintptr_t(__fastcall*)(uintptr_t ownerEntityHandlePtr, uint64_t itemId);

using PFN_AbilityActivate    = void(__fastcall*)(uintptr_t ability, uintptr_t bpComp);
using PFN_AbilityUpdate      = void(__fastcall*)(uintptr_t ability, float dt, uintptr_t bpComp);
using PFN_AbilityDtor        = void(__fastcall*)(uintptr_t ability, uint32_t flags);
using PFN_GearGridInit          = void(__fastcall*)(uintptr_t grid, uintptr_t gridDescRef, uint32_t seed, uintptr_t initParams);
using PFN_GearGridValidateDesc  = bool(__fastcall*)(uintptr_t grid, uintptr_t outErrStr);
using PFN_InventoryItemUnpack   = void(__fastcall*)(uintptr_t dstItem, uintptr_t srcPacked);
using PFN_GearGridClearColumn   = void(__fastcall*)(uintptr_t colBase);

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
uintptr_t        g_addr_Global_InvalidDbRef     = 0;
uintptr_t        g_addr_Global_InvalidEntHandle = 0;
uintptr_t        g_addr_Global_ReviveService    = 0;
uintptr_t        g_addr_Global_ParticleMgr      = 0;
uintptr_t        g_addr_Global_LocalPlayerMgr   = 0;
uintptr_t        g_addr_Global_PlayerService    = 0;
uintptr_t        g_addr_Global_Fall2            = 0;
uintptr_t        g_addr_Global_Fire1            = 0;
uintptr_t        g_addr_Global_Fire2            = 0;
uintptr_t        g_addr_Global_Drown            = 0;
symres::ModuleCodeView g_gameView{};
uintptr_t        g_resolvedStartSuperAddr = 0;
bool             g_usedExactFastPath      = false;
std::wstring     g_moduleDir;
std::wstring     g_iniPath;
std::wstring     g_logPath;
std::mutex       g_logMutex;
std::atomic<bool>g_shuttingDown{false};
std::atomic<bool>g_hooksInstalled{false};
std::atomic<bool>g_initStarted{false};
HANDLE           g_instanceMutex = nullptr;

supremo::ModConfig g_cfg{};

// Trampolines to originals
PFN_StartSuper          g_origStartSuper          = nullptr;
PFN_TryStartSuper       g_origTryStartSuper       = nullptr;
PFN_OnNetReplicatedSuperState g_origOnNetReplicatedSuperState = nullptr;
PFN_OnEnterSupremoState g_origOnEnterSupremoState = nullptr;
PFN_BackpackUpdate      g_origBackpackUpdate      = nullptr;
PFN_CanWaitForRevive    g_origCanWaitForRevive    = nullptr;
PFN_ManageDeathOrDown   g_origManageDeathOrDown   = nullptr;
PFN_HandleDamageStim    g_origHandleDamageStim    = nullptr;
PFN_IsTargetInDeepWater g_origIsTargetInDeepWater = nullptr;
PFN_CanTriggerSuper     g_origCanTriggerSuper     = nullptr;
PFN_SetIsDead           g_origSetIsDead           = nullptr;
PFN_ApplyDamage         g_origApplyDamage         = nullptr;
PFN_AbilityActivate      g_origHunterVisionDeactivate = nullptr;
PFN_GearGridValidateDesc g_origGearGridValidateDesc   = nullptr;
PFN_InventoryItemUnpack  g_origInventoryItemUnpack    = nullptr;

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
PFN_ExtinguishFire     g_fnExtinguishFire     = nullptr;
PFN_RequestRevive      g_fnRequestRevive      = nullptr;
PFN_PushTriggerFloat   g_fnPushTriggerFloat   = nullptr;
PFN_PushTriggerBool    g_fnPushTriggerBool    = nullptr;
PFN_ClearTrigger       g_fnClearTrigger       = nullptr;
PFN_HasTrigger         g_fnHasTrigger         = nullptr;
PFN_IsActionAllowed    g_fnIsActionAllowed    = nullptr;
PFN_IsInState          g_fnIsInState          = nullptr;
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
PFN_ArtilleryVfxStop       g_fnArtilleryVfxStop       = nullptr;
PFN_FindLocalPlayerByEntId g_fnFindLocalPlayerByEntId = nullptr;
PFN_CNetObjectRef_IsValid  g_fnNetObjIsValid          = nullptr;
PFN_IsValidItemDescRef     g_fnIsValidItemDescRef     = nullptr;
PFN_IsLocalPlayerHandle    g_fnIsLocalPlayerHandle    = nullptr;
PFN_GetHunterVisionWpnItemId g_fnGetHunterVisionWpnItemId = nullptr;
PFN_GetWpnCompByItemId       g_fnGetWpnCompByItemId       = nullptr;
PFN_GearGridInit             g_fnGearGridInitOrReconcile  = nullptr;
PFN_GearGridClearColumn      g_fnGearGridClearColumn      = nullptr;
bool                       g_isPlayerLocalVerified    = false;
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
hook::HookEntry g_hkOnNetReplicatedSuperState{};
hook::HookEntry g_hkOnEnterSupremoState{};
hook::HookEntry g_hkBackpackUpdate{};
hook::HookEntry g_hkCanWaitForRevive{};
hook::HookEntry g_hkManageDeathOrDown{};
hook::HookEntry g_hkHandleDamageStim{};
hook::HookEntry g_hkIsTargetInDeepWater{};
hook::HookEntry g_hkCanTriggerSuper{};
hook::HookEntry g_hkSetIsDead{};
hook::HookEntry g_hkApplyDamage{};
hook::HookEntry g_hkHunterVisionDeactivate{};
hook::HookEntry g_hkGearGridValidateDesc{};
hook::HookEntry g_hkInventoryItemUnpack{};

// Live gameplay tracking
uintptr_t        g_activeBpComp             = 0;
uint64_t         g_activeBpEntityId         = 0;
uint64_t         g_lastObservedEquippedId   = 0;
double           g_lastComboTriggerSec      = -100.0;
double           g_lastClientManualCancelSec = -100.0;
bool             g_activeBpIsCoopClient     = false;
bool             g_loggedRejectDiag         = false;
bool             g_bpCompValidated          = false;
uintptr_t        g_reviveService            = 0;
uintptr_t        g_syncedReviveService      = 0;
struct RemoteBpCacheEntry {
    uintptr_t bpComp   = 0;
    uint64_t  entityId = 0;
};
RemoteBpCacheEntry g_remoteBpCache[4]{};
size_t             g_remoteBpCacheCursor    = 0;
uintptr_t        g_playerCounters           = 0;
bool             g_playerCountersValidated  = false;
uintptr_t        g_validatedSubCtr[5]       = { 0, 0, 0, 0, 0 }; // 0=F070,1=F068,2=48,3=F078,4=F080
PFN_GetLifeState g_playerLifeStateFn        = nullptr;
uintptr_t        g_triadorMedicAbility      = 0;
uintptr_t g_medicEmpAbility          = 0;
uintptr_t g_medicFirebombAbility     = 0;
bool      g_medicFirebombValidated   = false;
uint32_t  g_cachedFall2Hash          = 0;
uint32_t  g_cachedFire1Hash          = 0;
uint32_t  g_cachedFire2Hash          = 0;
uint32_t  g_cachedDrownHash          = 0;

inline bool IsLikelyUserPtr(uintptr_t p) {
    return p >= 0x10000ULL && p < 0x00007FFFFFFFFFFFULL && (p & 0x7ULL) == 0;
}

inline bool IsLikelyCodePtr(uintptr_t p) {
    return p >= 0x10000ULL && p < 0x00007FFFFFFFFFFFULL;
}

inline bool TryReadEntityIdFromWrapperPtrFast(uintptr_t wrapperPtrLoc, uint64_t& outEntityId) {
    outEntityId = 0;
    if (!IsLikelyUserPtr(wrapperPtrLoc)) return false;
    const uintptr_t wrapper = *reinterpret_cast<const uintptr_t*>(wrapperPtrLoc);
    if (!IsLikelyUserPtr(wrapper)) return false;
    const uint64_t entId = *reinterpret_cast<const uint64_t*>(wrapper);
    if (entId == 0 || entId == ~0ULL) return false;
    outEntityId = entId;
    return true;
}

void LogLine(const char* fmt, ...);

bool QueryIsLocalPlayerEntityId(uint64_t entityId, bool* outCanCacheRemote = nullptr) {
    if (outCanCacheRemote) *outCanCacheRemote = false;
    if (entityId == 0 || entityId == ~0ULL || !g_gameBase) return false;

    bool hasLocalPlayerMgr = false;
    bool localMgrHasAnyPlayer = false;
    bool foundInLocalPlayerMgr = false;
    if (g_fnFindLocalPlayerByEntId && g_addr_Global_LocalPlayerMgr) {
        const uintptr_t pMgr = *reinterpret_cast<const uintptr_t*>(g_addr_Global_LocalPlayerMgr);
        if (IsLikelyUserPtr(pMgr)) {
            hasLocalPlayerMgr = true;
            const uint64_t countCap = *reinterpret_cast<const uint64_t*>(pMgr + 0x40);
            localMgrHasAnyPlayer = (((countCap >> 32) & 0x7FFFFFFFULL) > 0);
            if (localMgrHasAnyPlayer) {
                foundInLocalPlayerMgr = (g_fnFindLocalPlayerByEntId(pMgr, entityId) != 0);
            }
        }
    }

    bool hasPlayerService = false;
    bool serviceFoundPlayer = false;
    bool serviceSaysLocal = false;
    if (!(hasLocalPlayerMgr && localMgrHasAnyPlayer) && g_isPlayerLocalVerified && g_addr_Global_PlayerService) {
        const uintptr_t pSvc = *reinterpret_cast<const uintptr_t*>(g_addr_Global_PlayerService);
        if (IsLikelyUserPtr(pSvc)) {
            hasPlayerService = true;
            const uintptr_t iface = pSvc + 0x10;
            const uintptr_t ifaceVt = *reinterpret_cast<const uintptr_t*>(iface);
            if (IsLikelyUserPtr(ifaceVt)) {
                using PFN_FindOnlinePlayer = uintptr_t(__fastcall*)(uintptr_t ifacePtr, const uint64_t* entIdPtr);
                const uintptr_t fnFindAddr = *reinterpret_cast<const uintptr_t*>(ifaceVt + 0x48);
                if (IsLikelyCodePtr(fnFindAddr)) {
                    const uintptr_t pOnlinePlayer = reinterpret_cast<PFN_FindOnlinePlayer>(fnFindAddr)(iface, &entityId);
                    if (IsLikelyUserPtr(pOnlinePlayer)) {
                        const uintptr_t pvt = *reinterpret_cast<const uintptr_t*>(pOnlinePlayer);
                        if (IsLikelyUserPtr(pvt)) {
                            using PFN_PlayerIsLocal = bool(__fastcall*)(uintptr_t playerObj);
                            const uintptr_t fnIsLocalAddr = *reinterpret_cast<const uintptr_t*>(pvt + 0x48);
                            if (IsLikelyCodePtr(fnIsLocalAddr)) {
                                serviceFoundPlayer = true;
                                serviceSaysLocal = reinterpret_cast<PFN_PlayerIsLocal>(fnIsLocalAddr)(pOnlinePlayer);
                            }
                        }
                    }
                }
            }
        }
    }

    if (outCanCacheRemote) {
        *outCanCacheRemote = (hasLocalPlayerMgr && localMgrHasAnyPlayer) || (hasPlayerService && serviceFoundPlayer);
    }

    return supremo::EvaluateIsLocalPlayerEntity(
        hasLocalPlayerMgr, localMgrHasAnyPlayer, foundInLocalPlayerMgr,
        hasPlayerService, serviceFoundPlayer, serviceSaysLocal);
}

inline bool IsCachedRemoteBp(uintptr_t bpComp, uint64_t entId) {
    if (!bpComp || entId == 0) return false;
    for (const auto& entry : g_remoteBpCache) {
        if (entry.bpComp == bpComp && entry.entityId == entId) return true;
    }
    return false;
}

void RecordRemoteBp(uintptr_t bpComp, uint64_t entId) {
    if (!bpComp || entId == 0) return;
    for (const auto& entry : g_remoteBpCache) {
        if (entry.bpComp == bpComp && entry.entityId == entId) return;
    }
    g_remoteBpCache[g_remoteBpCacheCursor] = { bpComp, entId };
    g_remoteBpCacheCursor = (g_remoteBpCacheCursor + 1) & 3;
    LogLine("[Coop] Ignoring remote player bpComp=0x%llX (entId=0x%llX)",
        static_cast<unsigned long long>(bpComp),
        static_cast<unsigned long long>(entId));
}

inline void ClearRemoteBpCache() {
    for (auto& entry : g_remoteBpCache) {
        entry = {};
    }
    g_remoteBpCacheCursor = 0;
}

bool IsLocalBackpackComp(uintptr_t bpComp, uint64_t* outEntityId = nullptr) {
    uint64_t entId = 0;
    if (!bpComp || !TryReadEntityIdFromWrapperPtrFast(bpComp + kOff_Bp_EntityWrapper, entId)) {
        if (outEntityId) *outEntityId = 0;
        return false;
    }
    if (outEntityId) *outEntityId = entId;
    if (bpComp == g_activeBpComp && entId == g_activeBpEntityId) {
        return true;
    }
    if (IsCachedRemoteBp(bpComp, entId)) {
        return false;
    }
    bool canCacheRemote = false;
    if (QueryIsLocalPlayerEntityId(entId, &canCacheRemote)) {
        return true;
    }
    if (canCacheRemote) {
        RecordRemoteBp(bpComp, entId);
    }
    return false;
}

bool IsLocalEntityHandleFast(const uintptr_t* targetHandle) {
    uint64_t entId = 0;
    if (!TryReadEntityIdFromWrapperPtrFast(reinterpret_cast<uintptr_t>(targetHandle), entId)) {
        return false;
    }
    if (g_activeBpEntityId != 0) {
        return entId == g_activeBpEntityId;
    }
    return QueryIsLocalPlayerEntityId(entId);
}

bool IsActiveBpValidated(uintptr_t bp) {
    return bp != 0 && bp == g_activeBpComp && g_bpCompValidated;
}

inline void ResetPlayerCountersValidation() {
    g_playerCountersValidated = false;
    for (size_t i = 0; i < 5; ++i) g_validatedSubCtr[i] = 0;
}

inline void ReadCachedFatalHashes(uint32_t& fall2, uint32_t& fire1, uint32_t& fire2, uint32_t& drown) {
    if (g_cachedFall2Hash == 0 && g_addr_Global_Fall2) hook::SafeRead(g_addr_Global_Fall2, g_cachedFall2Hash);
    if (g_cachedFire1Hash == 0 && g_addr_Global_Fire1) hook::SafeRead(g_addr_Global_Fire1, g_cachedFire1Hash);
    if (g_cachedFire2Hash == 0 && g_addr_Global_Fire2) hook::SafeRead(g_addr_Global_Fire2, g_cachedFire2Hash);
    if (g_cachedDrownHash == 0 && g_addr_Global_Drown) hook::SafeRead(g_addr_Global_Drown, g_cachedDrownHash);
    fall2 = g_cachedFall2Hash;
    fire1 = g_cachedFire1Hash;
    fire2 = g_cachedFire2Hash;
    drown = g_cachedDrownHash;
}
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
double g_qpcFreqUsInv                = 0.0;
double g_xinputNextProbeSec[4]       = { 0.0, 0.0, 0.0, 0.0 };

// Low-overhead post-cast performance audit (logs at PreStartSuper and +10s/+20s/+30s)
double   g_perfAuditStartSec         = 0.0;
uint32_t g_perfAuditStage            = 0; // 0=idle, 1/2/3=waiting for +10s/+20s/+30s
uint32_t g_perfFrames                = 0;
double   g_perfDtSumSec              = 0.0;
double   g_perfDtMaxSec              = 0.0;
uint64_t g_perfBpQpcSum              = 0;
uint64_t g_perfBpQpcMax              = 0;
uint32_t g_perfCanTriggerCalls       = 0;
uint32_t g_perfApplyDamageCalls      = 0;
uint64_t g_perfApplyDamageQpcSum     = 0;
std::atomic<uint32_t> g_perfFishGridChecks{0};
std::atomic<uint32_t> g_perfFishGridRepairs{0};
std::atomic<uint32_t> g_fishFixLogCount{0};
std::atomic<double>   g_lastFishFixLogSec{-100.0};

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

bool     g_downedInWater                = false;
uint32_t g_prevLifeState                = 0;
bool     g_loggedWaterSuppress          = false;
bool     g_loggedCanTriggerOverride     = false;
bool     g_loggedSetIsDeadBlock         = false;
bool     g_loggedApplyDamageBlock       = false;
bool     g_pendingWaterSelfRevive       = false;
bool     g_inWaterAutoSelfRevive        = false;
bool     g_directReviveRequested        = false;
bool     g_inLocalStartSuper            = false;
bool     g_downedKeyWasEarlyUnready     = false;
double   g_downedEnteredSec             = 0.0;
double   g_downedSuperKeyPressSec       = 0.0;
double   g_downedReadySinceSec          = 0.0;
double   g_downedAnimStartSec           = 0.0;
double   g_selfReviveStartSuperSec      = 0.0;
double   g_selfReviveInProgressUntilSec = 0.0;
double   g_postReviveWatchUntilSec      = 0.0;
double   g_stuckDownedSinceSec          = 0.0;
double   g_lastStuckRecoverySec         = 0.0;
int      g_stuckRecoveryAttempts        = 0;

supremo::MedicSalvoState g_medicSalvo{};

// ============================================================================
// Logging & Timing Helpers
// ============================================================================

double NowSeconds() {
    if (g_qpcFreqInv == 0.0) {
        LARGE_INTEGER freq{};
        QueryPerformanceFrequency(&freq);
        g_qpcFreqInv   = (freq.QuadPart > 0) ? (1.0 / static_cast<double>(freq.QuadPart)) : 0.0;
        g_qpcFreqUsInv = g_qpcFreqInv * 1000000.0;
    }
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    return static_cast<double>(now.QuadPart) * g_qpcFreqInv;
}

uint64_t ReadQpcTicks() {
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    return static_cast<uint64_t>(now.QuadPart);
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
    static const DWORD kSelfPid = GetCurrentProcessId();
    HWND fg = GetForegroundWindow();
    if (!fg) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    return pid == kSelfPid;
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

bool IsGamepadCancelComboHeld(double now) {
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
        if (now < g_xinputNextProbeSec[i]) continue;
        XInputState st{};
        if (g_fnXInputGetState(i, &st) == ERROR_SUCCESS) {
            if ((st.Gamepad.wButtons & kXInputLbRb) == kXInputLbRb) {
                return true;
            }
        } else {
            // Throttle disconnected controller slots to avoid HID/USB enumeration stalls every frame
            g_xinputNextProbeSec[i] = now + 2.0;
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

void CheckIniHotReload(bool isFg) {
    const bool down = isFg && ((GetAsyncKeyState(g_cfg.hotReloadKey) & 0x8000) != 0);
    if (down && !g_prevHotReloadDown) {
        g_cfg = supremo::LoadConfigFromIni(g_iniPath);
        RefreshRemappedSuperKey();
        SyncReviveServiceLiveValues(g_reviveService);
        g_syncedReviveService = g_reviveService;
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
    double    retiredAtSec = 0.0;
};
std::vector<RetiredAbility> g_retiredAbilities;

void ReadParticleManagerCounts(uint32_t& outNonNull, uint32_t& outCap) {
    outNonNull = 0;
    outCap = 0;
    if (!g_addr_Global_ParticleMgr) return;
    uintptr_t mgr = 0;
    if (!hook::SafeRead(g_addr_Global_ParticleMgr, mgr) || !mgr) return;
    if (!hook::IsReadableMemory(mgr + 0x210, 0x10)) return;
    uintptr_t entries = 0;
    uint64_t countCap = 0;
    if (!hook::SafeRead(mgr + 0x210, entries) || !hook::SafeRead(mgr + 0x218, countCap)) return;
    const uint32_t cap = static_cast<uint32_t>((countCap >> 32) & 0x7FFFFFFFULL);
    if (!entries || cap == 0 || cap > 65536U) return;
    if (!hook::IsReadableMemory(entries, static_cast<size_t>(cap) * 16ULL)) return;
    uint32_t nonNull = 0;
    for (uint32_t i = 0; i < cap; ++i) {
        uintptr_t slotPtr = 0;
        std::memcpy(&slotPtr, reinterpret_cast<const void*>(entries + static_cast<size_t>(i) * 16ULL), sizeof(uintptr_t));
        if (slotPtr != 0) ++nonNull;
    }
    outNonNull = nonNull;
    outCap = cap;
}

void DestroyAbilityInstance(uintptr_t ability) {
    if (!ability) return;
    uintptr_t vtable = 0;
    if (!hook::SafeRead(ability, vtable)) return;
    uintptr_t dtorAddr = 0;
    if (!hook::SafeRead(vtable, dtorAddr) || !dtorAddr) return;
    reinterpret_cast<PFN_AbilityDtor>(dtorAddr)(ability, 1);
}

void RetireOrDestroyAbility(uintptr_t ability, uintptr_t pendingWaveOffset) {
    if (!ability) return;
    uintptr_t pending = 0;
    const bool fieldReadable = (pendingWaveOffset != 0) &&
        hook::SafeRead(ability + pendingWaveOffset, pending);
    uint8_t waveCompleted = 0;
    if (pending != 0) {
        hook::SafeRead(pending + kOff_Wave_Completed, waveCompleted);
    }
    const auto disp = supremo::EvaluateRetiredAbilityWave(
        fieldReadable, pending, waveCompleted != 0, 0.0, 3.0);
    if (disp != supremo::RetiredWaveDisposition::KeepWaiting) {
        if (pending != 0) {
            LogLine("[Lifecycle] Destroyed ability=0x%llX immediately (wave=0x%llX completed=%u)",
                static_cast<unsigned long long>(ability),
                static_cast<unsigned long long>(pending),
                static_cast<unsigned>(waveCompleted));
        }
        DestroyAbilityInstance(ability);
        return;
    }
    g_retiredAbilities.push_back({ ability, pendingWaveOffset, NowSeconds() });
    LogLine("[Lifecycle] Deferred destroy of ability=0x%llX (pending wave @ +0x%llX = 0x%llX, completed=0)",
        static_cast<unsigned long long>(ability),
        static_cast<unsigned long long>(pendingWaveOffset),
        static_cast<unsigned long long>(pending));
}

void PollRetiredAbilities(double now) {
    if (g_retiredAbilities.empty()) return;
    for (auto it = g_retiredAbilities.begin(); it != g_retiredAbilities.end(); ) {
        uintptr_t pending = 0;
        const bool fieldReadable =
            hook::SafeRead(it->ptr + it->pendingWaveOffset, pending);
        uint8_t waveCompleted = 0;
        if (pending != 0) {
            hook::SafeRead(pending + kOff_Wave_Completed, waveCompleted);
        }
        const double age = now - it->retiredAtSec;
        const auto disp = supremo::EvaluateRetiredAbilityWave(
            fieldReadable, pending, waveCompleted != 0, age, 3.0);
        if (disp != supremo::RetiredWaveDisposition::KeepWaiting) {
            const char* reason = "cleared";
            if (disp == supremo::RetiredWaveDisposition::DestroyWaveCompletedFlag) {
                reason = "waveCompleted";
            } else if (disp == supremo::RetiredWaveDisposition::DestroyTimeoutCancel) {
                reason = "timeoutCancel";
            }
            LogLine("[Lifecycle] Destroying retired ability=0x%llX (reason=%s, wave=0x%llX, age=%.2fs)",
                static_cast<unsigned long long>(it->ptr),
                reason,
                static_cast<unsigned long long>(pending),
                age);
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
        uint32_t  idHash54 = 0;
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
                        uint32_t h00 = 0, h28 = 0, idHash54 = 0;
                        hook::SafeRead(slot + 0x00, h00);
                        hook::SafeRead(slot + 0x28, h28);
                        hook::SafeRead(slot + 0x54, idHash54);
                        if (h00 != 0xFFFFFFFFU || h28 != 0xFFFFFFFFU) {
                            saved[patched++] = { slot, h00, h28, idHash54 };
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
    if (patched > 0) {
        LogLine("[MedicCombo] EMP_v9 spawned with Root bone fallback (patched=%u, slot0 idHash54=0x%08X)",
            patched, saved[0].idHash54);
    } else {
        LogLine("[MedicCombo] EMP_v9 spawned with Root bone fallback (patched=0)");
    }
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
    const uintptr_t invalidHandleWrapper = g_addr_Global_InvalidEntHandle;
    if (!invalidHandleWrapper) return;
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

void StopArtilleryVfxBeforeRemove(uintptr_t bpComp, const char* stageTag) {
    if (!bpComp) return;
    const uintptr_t curWpnEnt = GetEquippedBackpackWeaponEntity(bpComp);
    if (!curWpnEnt) return;
    const uintptr_t artStrat = ResolveArtilleryStrat(curWpnEnt);
    if (!artStrat) return;

    uint64_t vecCountCap = 0;
    uint32_t singleHandle = 0;
    hook::SafeRead(artStrat + 0xE0, vecCountCap);
    hook::SafeRead(artStrat + 0xE8, singleHandle);
    const uint32_t vecHandles = static_cast<uint32_t>((vecCountCap >> 32) & 0x7FFFFFFFULL);

    // Clear burstActive so CArtilleryFireStrategy won't kick off new spawns during teardown
    hook::SafeWrite<uint8_t>(artStrat + 0xA08, 0);

    // Pump async pools once so pending spawn callbacks drain safely before teardown
    if (g_fnPoolUpdate) {
        g_fnPoolUpdate(artStrat + 0x8D8);
        g_fnPoolUpdate(artStrat + 0x970);
    }

    if (g_fnArtilleryVfxStop) {
        g_fnArtilleryVfxStop(artStrat);
    }

    LogLine("[MedicSalvo] Stopped Artillery VFX (%s: artStrat=0x%llX, vecHandles=%u, singleHandle=0x%08X)",
        stageTag ? stageTag : "?",
        static_cast<unsigned long long>(artStrat),
        vecHandles,
        singleHandle);
}

void CleanupTempBackpackWeapons(uintptr_t bpComp) {
    const bool hadExt = g_addedTempExtWpn;
    const bool hadFan = g_addedTempFanWpn;
    if (!hadExt && !hadFan) {
        ResetActiveArtilleryState();
        return;
    }
    if (bpComp) {
        StopArtilleryVfxBeforeRemove(bpComp, "FinalCleanup");
    }
    ResetActiveArtilleryState();
    g_tempWpnCleanupAtSec = 0.0;
    if (bpComp) {
        if (hadExt) RemoveSingleTempBackpackWeapon(bpComp, supremo::kWpnArtilleryStrike);
        if (hadFan) RemoveSingleTempBackpackWeapon(bpComp, supremo::kWpnPoisonStrike);
        const uintptr_t curWpnEntAfter = GetEquippedBackpackWeaponEntity(bpComp);
        uint32_t pNonNull = 0, pCap = 0;
        ReadParticleManagerCounts(pNonNull, pCap);
        LogLine("[MedicSalvo] Removed temporary backpack weapons cleanly (ext=%d, fan=%d, curWpnAfter=0x%llX, particles=%u/%u)",
            hadExt ? 1 : 0, hadFan ? 1 : 0,
            static_cast<unsigned long long>(curWpnEntAfter),
            pNonNull, pCap);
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
        uint32_t fbPartHandle = 0;
        int32_t fbRayId = -1;
        hook::SafeRead(g_medicFirebombAbility + 0x98, fbPartHandle);
        hook::SafeRead(g_medicFirebombAbility + 0x9C, fbRayId);
        if (bpComp) {
            ScopedBackpackDbRefSwap swap(bpComp, supremo::kBpFurioso);
            if (swap.active) {
                hook::SafeWrite<uint8_t>(g_medicFirebombAbility + 0x7C, 0);
                if (g_fnFirebombDeactivate) g_fnFirebombDeactivate(g_medicFirebombAbility, bpComp);
            }
        }
        LogLine("[MedicCombo] Firebomb cleanup state (partHandle98=0x%08X, rayId9C=%d)", fbPartHandle, fbRayId);
        RetireOrDestroyAbility(g_medicFirebombAbility, kOff_Firebomb_PendingWavePtr);
        g_medicFirebombAbility = 0;
        g_medicFirebombValidated = false;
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

void TriggerInstantExtinguish(uintptr_t countersComp) {
    if (!countersComp || !g_fnExtinguishFire) return;
    g_fnExtinguishFire(countersComp);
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
        if (c && (c != g_playerCounters || !g_playerLifeStateFn)) {
            if (c != g_playerCounters) {
                g_playerCounters = c;
                ResetPlayerCountersValidation();
                g_playerCountersValidated = hook::IsReadableMemory(c, 0xF198);
            }
            g_playerLifeStateFn = nullptr;
            uintptr_t vtable = 0;
            uintptr_t getLifeAddr = 0;
            if (hook::SafeRead(c, vtable) && hook::SafeRead(vtable + 0x138, getLifeAddr) && getLifeAddr) {
                g_playerLifeStateFn = reinterpret_cast<PFN_GetLifeState>(getLifeAddr);
            }
        }
    }
}

uint32_t GetLocalPlayerLifeState() {
    if (!g_playerCounters) return 0;
    if (g_playerLifeStateFn) {
        return g_playerLifeStateFn(g_playerCounters);
    }
    if (!hook::IsReadableMemory(g_playerCounters, sizeof(uintptr_t))) return 0;
    uintptr_t vtable = 0;
    uintptr_t getLifeAddr = 0;
    if (hook::SafeRead(g_playerCounters, vtable) && hook::SafeRead(vtable + 0x138, getLifeAddr) && getLifeAddr) {
        g_playerLifeStateFn = reinterpret_cast<PFN_GetLifeState>(getLifeAddr);
        return g_playerLifeStateFn(g_playerCounters);
    }
    return 0;
}

uintptr_t GetLiveReviveService() {
    if (g_reviveService && hook::IsReadableMemory(g_reviveService, 0xF0)) {
        return g_reviveService;
    }
    uintptr_t svc = 0;
    if (g_addr_Global_ReviveService && hook::SafeRead(g_addr_Global_ReviveService, svc) &&
        svc && hook::IsReadableMemory(svc, 0xF0))
    {
        g_reviveService = svc;
        return svc;
    }
    return 0;
}

void RefillLocalPlayerOxygen(uintptr_t countersComp, const char* reason, bool onlyIfLow = false) {
    if (!countersComp || !hook::IsReadableMemory(countersComp + 0xF190, sizeof(uintptr_t))) return;
    uintptr_t oxCounter = 0;
    if (!hook::SafeRead(countersComp + 0xF190, oxCounter) || !oxCounter || !hook::IsReadableMemory(oxCounter, 0x20)) {
        return;
    }
    float curOx = 0.0f;
    float maxOx = 0.0f;
    if (!hook::SafeRead(oxCounter + 0x18, curOx) || !hook::SafeRead(oxCounter + 0x1C, maxOx)) {
        return;
    }
    if (!(maxOx > 0.1f && maxOx < 100000.0f)) {
        return;
    }
    if (onlyIfLow && curOx >= maxOx * 0.50f) {
        return;
    }
    uintptr_t vtable = 0;
    uintptr_t setValueAddr = 0;
    if (hook::SafeRead(oxCounter, vtable) && hook::SafeRead(vtable + 0x38, setValueAddr) && setValueAddr) {
        using PFN_SetCounterValue = void(__fastcall*)(uintptr_t, float, uint64_t, uint64_t);
        reinterpret_cast<PFN_SetCounterValue>(setValueAddr)(oxCounter, maxOx, 0, 0);
        LogLine("[SelfRevivePriority] Refilled oxygen (%.1f -> %.1f) [%s]", curOx, maxOx, reason ? reason : "?");
    }
}

void ResetDownedWaterState() {
    g_downedInWater                = false;
    g_loggedWaterSuppress          = false;
    g_loggedCanTriggerOverride     = false;
    g_loggedSetIsDeadBlock         = false;
    g_loggedApplyDamageBlock       = false;
    g_pendingWaterSelfRevive       = false;
    g_inWaterAutoSelfRevive        = false;
    g_directReviveRequested        = false;
    g_downedKeyWasEarlyUnready     = false;
    g_downedEnteredSec             = 0.0;
    g_downedSuperKeyPressSec       = 0.0;
    g_downedReadySinceSec          = 0.0;
    g_downedAnimStartSec           = 0.0;
    g_selfReviveStartSuperSec      = 0.0;
    g_selfReviveInProgressUntilSec = 0.0;
    g_downedInvulUntilSec          = 0.0;
}

void ResetPostReviveWatch() {
    g_postReviveWatchUntilSec = 0.0;
    g_stuckDownedSinceSec     = 0.0;
    g_lastStuckRecoverySec    = 0.0;
    g_stuckRecoveryAttempts   = 0;
}

uint32_t ReadDamageInfoStimHash(uintptr_t damageInfo) {
    uint32_t h = 0;
    if (damageInfo) {
        hook::SafeRead(damageInfo + kOff_DamageInfo_StimHash, h);
    }
    return h;
}

uint32_t ReadDamageStimHash(uintptr_t damageStim) {
    uint32_t h = 0;
    if (damageStim) {
        hook::SafeRead(damageStim + kOff_DamageStim_StimHash, h);
    }
    return h;
}

float ReadHealthSubCounterValue(uintptr_t countersComp, uintptr_t subCounterOff, size_t cacheSlot = 5) {
    if (!countersComp) return 0.0f;
    uintptr_t ctr = 0;
    if (countersComp == g_playerCounters && g_playerCountersValidated && subCounterOff <= 0xF190) {
        std::memcpy(&ctr, reinterpret_cast<const void*>(countersComp + subCounterOff), sizeof(uintptr_t));
    } else if (!hook::SafeRead(countersComp + subCounterOff, ctr)) {
        return 0.0f;
    }
    if (ctr < 0x10000ULL || (ctr & 0x7ULL) != 0) {
        return 0.0f;
    }
    float val = 0.0f;
    if (countersComp == g_playerCounters && cacheSlot < 5 && g_validatedSubCtr[cacheSlot] == ctr) {
        std::memcpy(&val, reinterpret_cast<const void*>(ctr + 0x18), sizeof(float));
    } else {
        if (!hook::SafeRead(ctr + 0x18, val)) {
            return 0.0f;
        }
        if (countersComp == g_playerCounters && cacheSlot < 5) {
            g_validatedSubCtr[cacheSlot] = ctr;
        }
    }
    if (!(val > 0.0f && val < 1e9f)) {
        return 0.0f;
    }
    return val;
}

bool IsManualCancelProtected(double now) {
    if (!g_cfg.protectManualCancelDuringAnim) return false;
    if (now < g_animProtectUntilSec) return true;
    if (g_medicSalvo.stage != supremo::MedicSalvoStage::Idle) return true;
    if (g_activeArtStrat != 0) return true;
    return false;
}

void QueryBackpackNetState(uintptr_t bpComp, bool& outNetValid, bool& outIsMaster, bool& outIsReplica);

void PerformManualCancel(uintptr_t bpComp) {
    if (!bpComp || !g_fnStopSuper) return;
    bool netValid = false;
    bool isMaster = false;
    bool isReplica = false;
    QueryBackpackNetState(bpComp, netValid, isMaster, isReplica);
    const bool isCoopClient = supremo::ShouldInvokeStartSuperViaRpc(netValid, isMaster, isReplica);
    g_activeBpIsCoopClient = isCoopClient;
    if (isCoopClient) {
        g_lastClientManualCancelSec = NowSeconds();
    }
    LogLine("[ManualCancel] Stopping active Super on bpComp=0x%llX (isClient=%d)",
        static_cast<unsigned long long>(bpComp), isCoopClient ? 1 : 0);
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
    if (isSelfRevive) {
        g_downedAnimStartSec = now;
        g_selfReviveInProgressUntilSec = std::max(g_selfReviveInProgressUntilSec, now + 6.0);
        g_downedInvulUntilSec = std::max(g_downedInvulUntilSec, now + 5.2);
        const bool swimming = (localPawn && g_fnIsPawnSwimming) ? (g_fnIsPawnSwimming(localPawn) != 0) : false;
        if (g_downedInWater || swimming) {
            RefillLocalPlayerOxygen(g_playerCounters, "SelfReviveAnimStart", false);
        }
        LogLine("[SelfRevive] OnEnterSupremoState entered while Downed (isSelfRevive=1, inWater=%d, swim=%d)",
            g_downedInWater ? 1 : 0, swimming ? 1 : 0);
    }

    const int detectedVk = DetectHeldSupremoKey();
    if (detectedVk != 0) {
        g_detectedSuperVk = detectedVk;
    }
    g_superStartSec = now;
    g_prevCancelKeyDown = true;

    if (!g_cfg.enableMedicCombo || !g_cfg.medicEarlyLaunchOnAnimStart || !supremo::IsMedicComboBackpack(equippedId)) {
        return;
    }

    if (g_medicSalvo.stage == supremo::MedicSalvoStage::Idle && (now - g_earlySalvoArmedSec) > 0.50) {
        ArmMedicSalvo(now, "AnimStart(t=0.00s)");
        g_earlySalvoArmedSec = now;
    }
}

void QueryBackpackNetState(uintptr_t bpComp, bool& outNetValid, bool& outIsMaster, bool& outIsReplica) {
    outNetValid = false;
    outIsMaster = false;
    outIsReplica = false;
    if (!bpComp || !g_fnNetObjIsValid || !hook::IsReadableMemory(bpComp + kOff_Bp_NetObjRef, sizeof(uintptr_t))) {
        return;
    }
    const uintptr_t netObjRef = bpComp + kOff_Bp_NetObjRef;
    if (!g_fnNetObjIsValid(netObjRef)) {
        return;
    }
    uintptr_t netObj = 0;
    if (!hook::SafeRead(netObjRef, netObj) || !IsLikelyUserPtr(netObj)) {
        return;
    }
    uintptr_t vt = 0;
    if (!hook::SafeRead(netObj, vt) || !IsLikelyUserPtr(vt) || !hook::IsReadableMemory(vt + 0x78, sizeof(uintptr_t))) {
        return;
    }
    outNetValid = true;
    using PFN_NetBool = bool(__fastcall*)(uintptr_t obj);
    uintptr_t fnMaster = 0;
    uintptr_t fnReplica = 0;
    if (hook::SafeRead(vt + 0x70, fnMaster) && IsLikelyCodePtr(fnMaster)) {
        outIsMaster = reinterpret_cast<PFN_NetBool>(fnMaster)(netObj);
    }
    if (hook::SafeRead(vt + 0x78, fnReplica) && IsLikelyCodePtr(fnReplica)) {
        outIsReplica = reinterpret_cast<PFN_NetBool>(fnReplica)(netObj);
    }
}

void InspectAndHealBackpackPassive(uintptr_t bpComp, uint64_t entId, uint64_t equippedId, const char* reason) {
    if (!bpComp) return;

    uintptr_t bpDef = 0;
    uint64_t passiveId = 0;
    bool validDesc = false;
    if (g_fnDbRefLookup) {
        bpDef = g_fnDbRefLookup(bpComp + kOff_Bp_DbRef);
        if (IsLikelyUserPtr(bpDef) && hook::IsReadableMemory(bpDef + kOff_BpDef_PassiveGadget, 0x10)) {
            hook::SafeRead(bpDef + kOff_BpDef_PassiveGadget, passiveId);
            if (g_fnIsValidItemDescRef) {
                validDesc = g_fnIsValidItemDescRef(bpDef + kOff_BpDef_PassiveGadget);
            }
        }
    }

    bool netValid = false;
    bool isMaster = false;
    bool isReplica = false;
    QueryBackpackNetState(bpComp, netValid, isMaster, isReplica);
    g_activeBpIsCoopClient = supremo::ShouldInvokeStartSuperViaRpc(netValid, isMaster, isReplica);
    const bool officialIsLocal = g_fnIsLocalPlayerHandle
        ? g_fnIsLocalPlayerHandle(bpComp + kOff_Bp_EntityWrapper)
        : false;

    LogLine("[Bind] (%s) bpComp=0x%llX entId=0x%llX equippedId=%llu bpDef=0x%llX passiveGadgetId=%llu validDesc=%d net=(valid=%d,master=%d,replica=%d) officialIsLocal=%d",
        reason ? reason : "?",
        static_cast<unsigned long long>(bpComp),
        static_cast<unsigned long long>(entId),
        static_cast<unsigned long long>(equippedId),
        static_cast<unsigned long long>(bpDef),
        static_cast<unsigned long long>(passiveId),
        validDesc ? 1 : 0,
        netValid ? 1 : 0,
        isMaster ? 1 : 0,
        isReplica ? 1 : 0,
        officialIsLocal ? 1 : 0);

    uintptr_t inv = g_fnGetInventory ? g_fnGetInventory(bpComp) : 0;
    uintptr_t vtable = 0;
    uintptr_t addrAddItemToMap = 0;
    uintptr_t addrAddItem = 0;
    uintptr_t addrHasItemInMap = 0;
    uintptr_t addrGetItemInSlot = 0;
    uintptr_t addrEquipPassive = 0;
    uintptr_t addrHasItemInPockets = 0;
    const bool invReady =
        IsLikelyUserPtr(inv) &&
        hook::IsReadableMemory(inv, sizeof(uintptr_t)) &&
        hook::SafeRead(inv, vtable) &&
        IsLikelyUserPtr(vtable) &&
        hook::IsReadableMemory(vtable, 0x690) &&
        hook::SafeRead(vtable + 0x168, addrAddItemToMap) &&
        hook::SafeRead(vtable + 0x180, addrAddItem) &&
        hook::SafeRead(vtable + 0x188, addrHasItemInMap) &&
        hook::SafeRead(vtable + 0x3E0, addrGetItemInSlot) &&
        hook::SafeRead(vtable + 0x5D8, addrEquipPassive) &&
        hook::SafeRead(vtable + 0x688, addrHasItemInPockets) &&
        IsLikelyCodePtr(addrAddItemToMap) &&
        IsLikelyCodePtr(addrAddItem) &&
        IsLikelyCodePtr(addrHasItemInMap) &&
        IsLikelyCodePtr(addrGetItemInSlot) &&
        IsLikelyCodePtr(addrEquipPassive) &&
        IsLikelyCodePtr(addrHasItemInPockets);

    if (!invReady) {
        if (supremo::ShouldSelfHealNoFireJetpack(true, netValid, isMaster, validDesc, passiveId)) {
            LogLine("[PassiveHeal] Skipped Jetpack_NoFire heal: inv=0x%llX or vtable unreadable",
                static_cast<unsigned long long>(inv));
        }
        return;
    }

    using PFN_AddItemToMap       = uint32_t(__fastcall*)(uintptr_t invPtr, uint64_t itemId, uint32_t count, int32_t flags);
    using PFN_AddItem            = uint32_t(__fastcall*)(uintptr_t invPtr, uint64_t itemId, uint32_t flags);
    using PFN_HasItemInMap       = bool(__fastcall*)(uintptr_t invPtr, uint64_t itemId);
    using PFN_GetItemInSlot      = uint64_t(__fastcall*)(uintptr_t invPtr, uint32_t slot);
    using PFN_EquipPassiveGadget = bool(__fastcall*)(uintptr_t invPtr, uint64_t itemId);
    using PFN_HasItemInPockets   = bool(__fastcall*)(uintptr_t invPtr, uint64_t itemId, uint32_t* outPocket, uint32_t* outSubPocket);

    auto fnAddItemToMap     = reinterpret_cast<PFN_AddItemToMap>(addrAddItemToMap);
    auto fnAddItem          = reinterpret_cast<PFN_AddItem>(addrAddItem);
    auto fnHasItemInMap     = reinterpret_cast<PFN_HasItemInMap>(addrHasItemInMap);
    auto fnGetItemInSlot    = reinterpret_cast<PFN_GetItemInSlot>(addrGetItemInSlot);
    auto fnEquipPassive     = reinterpret_cast<PFN_EquipPassiveGadget>(addrEquipPassive);
    auto fnHasItemInPockets = reinterpret_cast<PFN_HasItemInPockets>(addrHasItemInPockets);

    const uint64_t slot14Before = fnGetItemInSlot(inv, 0x14U);
    const bool inMapBefore = (passiveId != 0) ? fnHasItemInMap(inv, passiveId) : false;
    uint32_t pocket = 0xFFFFFFFFU;
    uint32_t subPocket = 0xFFFFFFFFU;
    const bool inPocketBefore = (passiveId != 0) ? fnHasItemInPockets(inv, passiveId, &pocket, &subPocket) : false;

    const auto action = supremo::EvaluatePassiveGadgetHealAction(
        true, netValid, isMaster, validDesc, passiveId, slot14Before, inMapBefore, inPocketBefore);

    if (action == supremo::PassiveHealAction::None) {
        if (passiveId == supremo::kGadgetJetpackNoFire && slot14Before == passiveId && inMapBefore) {
            LogLine("[PassiveHeal] Healthy (slot14=%llu, inMap=1, inPocket=%d)",
                static_cast<unsigned long long>(slot14Before),
                inPocketBefore ? 1 : 0);
        }
        return;
    }

    const char* actionName = "Unknown";
    uint32_t addRes = 0;
    uint32_t mapAddRes = 0;
    bool eqRes = false;

    switch (action) {
    case supremo::PassiveHealAction::AddThenEquip:
        actionName = "AddThenEquip";
        addRes = fnAddItem(inv, passiveId, 0U);
        if (!fnHasItemInMap(inv, passiveId)) {
            mapAddRes = fnAddItemToMap(inv, passiveId, 1U, 0);
        }
        eqRes = fnEquipPassive(inv, passiveId);
        break;
    case supremo::PassiveHealAction::DirectMapInsertThenEquip:
        actionName = "DirectMapInsertThenEquip";
        mapAddRes = fnAddItemToMap(inv, passiveId, 1U, 0);
        eqRes = fnEquipPassive(inv, passiveId);
        break;
    case supremo::PassiveHealAction::EquipOnly:
        actionName = "EquipOnly";
        eqRes = fnEquipPassive(inv, passiveId);
        break;
    default:
        return;
    }

    const bool inMapAfter = fnHasItemInMap(inv, passiveId);
    const uint64_t slot14After = fnGetItemInSlot(inv, 0x14U);
    LogLine("[PassiveHeal] action=%s id=%llu inv=0x%llX inMap:%d->%d inPocket:%d(%u,%u) slot14:%llu->%llu addRes=0x%X mapAddRes=0x%X eqRes=%d net=(valid=%d,master=%d,replica=%d)",
        actionName,
        static_cast<unsigned long long>(passiveId),
        static_cast<unsigned long long>(inv),
        inMapBefore ? 1 : 0,
        inMapAfter ? 1 : 0,
        inPocketBefore ? 1 : 0,
        pocket,
        subPocket,
        static_cast<unsigned long long>(slot14Before),
        static_cast<unsigned long long>(slot14After),
        addRes,
        mapAddRes,
        eqRes ? 1 : 0,
        netValid ? 1 : 0,
        isMaster ? 1 : 0,
        isReplica ? 1 : 0);
}

void TriggerSupremoComboEffects(
    uintptr_t bpComp,
    uint64_t equippedId,
    bool wasActive,
    bool isSwimmingNow,
    const char* sourceTag)
{
    const double now = NowSeconds();
    g_lastComboTriggerSec = now;
    if (supremo::IsMedicComboBackpack(equippedId) && g_cfg.enableMedicCombo) {
        const bool isFurioso = (equippedId == supremo::kBpFurioso);
        ExtendSelfDamageImmunity(now);
        CleanupMedicAuxAbilities(bpComp);
        LogLine("[MedicCombo] Firing sub-abilities (bp=%s, source=%s, bpComp=0x%llX, Refreshed=%d)...",
            isFurioso ? "Furioso" : "Medic",
            sourceTag ? sourceTag : "?",
            static_cast<unsigned long long>(bpComp), wasActive ? 1 : 0);
        if (g_cfg.medicGrantGladiadorOverheal) {
            InstantiateAndRunAbility(bpComp, supremo::kBpGladiador, g_fnAdrenalineActivate, false);
        }
        if (isFurioso && !g_triadorMedicAbility) {
            g_triadorMedicAbility = InstantiateAndRunAbility(bpComp, supremo::kBpMedic, g_fnMedicActivate, true);
        }
        float empRadius = 0.0f;
        float fbRadius = 0.0f;
        if (g_cfg.medicFireVoltaEmp) {
            g_medicEmpAbility = InstantiateAndRunAbility(
                bpComp, supremo::kBpVolta, g_fnEmpActivate, true, RunEmpVfxWithRootBoneFallback, &empRadius, 24.0f);
        }
        // Furioso natively fires its own Firebomb blast; only spawn aux Firebomb for Medic
        if (!isFurioso && g_cfg.medicFireFuriosoBlast) {
            g_medicFirebombAbility = InstantiateAndRunAbility(
                bpComp, supremo::kBpFurioso, g_fnFirebombActivate, true, nullptr, &fbRadius);
            g_medicFirebombValidated = (g_medicFirebombAbility != 0) && hook::IsReadableMemory(g_medicFirebombAbility, 0xB0);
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
        if (isSwimmingNow) {
            LogLine("[MedicCombo] Swimming active -> skipped backpack weapon salvo (Overheal + AreaHeal + EMP + Firebomb + 30s Buff active)");
        } else if (wasActive || (g_medicSalvo.stage == supremo::MedicSalvoStage::Idle && (now - g_earlySalvoArmedSec) > 2.5)) {
            char armTag[64]{};
            std::snprintf(armTag, sizeof(armTag), "%s%s",
                sourceTag ? sourceTag : "?",
                wasActive ? "Refresh" : "Fallback");
            ArmMedicSalvo(now, armTag);
        }
        LogLine("[MedicCombo] ActivateSuper(bp=%s, source=%s) DONE (EMP=%d/0x%llX r=%.1fm, Firebomb=%d/0x%llX r=%.1fm, AuxAreaHeal=0x%llX, Overheal=%d, Rockets=%d, Poison=%d, Refreshed=%d)",
            isFurioso ? "Furioso" : "Medic",
            sourceTag ? sourceTag : "?",
            g_cfg.medicFireVoltaEmp ? 1 : 0,
            static_cast<unsigned long long>(g_medicEmpAbility),
            empRadius,
            (!isFurioso && g_cfg.medicFireFuriosoBlast) ? 1 : 0,
            static_cast<unsigned long long>(g_medicFirebombAbility),
            fbRadius,
            static_cast<unsigned long long>(g_triadorMedicAbility),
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
        LogLine("[TriadorEnh] Activated (source=%s, Overheal=%d, ContinuousHeal=%d, Ability=0x%llX, Refreshed=%d)",
            sourceTag ? sourceTag : "?",
            g_cfg.triadorGrantGladiadorOverheal ? 1 : 0,
            g_cfg.triadorContinuousAreaHeal ? 1 : 0,
            static_cast<unsigned long long>(g_triadorMedicAbility),
            wasActive ? 1 : 0);
    }
}

void __fastcall Detour_StartSuper(uintptr_t bpComp) {
    uint64_t entId = 0;
    if (!IsLocalBackpackComp(bpComp, &entId)) {
        // Co-op Host executing OnRpcStartSuper for remote Client: keep Refresh-Only duration semantics
        // without triggering host-local combo effects.
        if (bpComp) {
            uint8_t remActive = 0;
            if (hook::SafeRead(bpComp + kOff_Bp_SuperActive, remActive) && remActive != 0) {
                hook::SafeWrite<float>(bpComp + kOff_Bp_ReadyTime, 0.0f);
                LogLine("[StartSuper] Host refreshed active remote client Super bpComp=0x%llX (entId=0x%llX)",
                    static_cast<unsigned long long>(bpComp),
                    static_cast<unsigned long long>(entId));
            }
        }
        g_origStartSuper(bpComp);
        return;
    }
    if (bpComp != g_activeBpComp || entId != g_activeBpEntityId) {
        ClearRemoteBpCache();
        g_activeBpComp = bpComp;
        g_activeBpEntityId = entId;
        g_lastObservedEquippedId = 0;
        g_bpCompValidated = (bpComp != 0) && hook::IsWritableMemory(bpComp, 0x140);
    }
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
    const bool wasDowned = (GetLocalPlayerLifeState() == 1);
    if (wasDowned) {
        g_selfReviveStartSuperSec = startNow;
        g_selfReviveInProgressUntilSec = std::max(g_selfReviveInProgressUntilSec, startNow + 6.0);
        g_downedInvulUntilSec = std::max(g_downedInvulUntilSec, startNow + 5.0);
        g_directReviveRequested = false;
        RefillLocalPlayerOxygen(g_playerCounters, "SelfReviveStartSuper", !g_downedInWater);
    }
    if (wasActive == 0) {
        if (wasDowned) {
            g_animProtectUntilSec = std::max(
                g_animProtectUntilSec,
                startNow + supremo::GetSuperAnimProtectionSeconds(equippedId, true));
        } else if (startNow >= g_animProtectUntilSec) {
            g_animProtectUntilSec = startNow + supremo::GetPostActivateAnimFallbackSeconds(equippedId);
        }
    }
    g_superStartSec = startNow;
    // Key is held on normal activation -> require release before second press cancels.
    // On automatic water self-revive, no key was pressed so keep key edge clear.
    g_prevCancelKeyDown = !g_inWaterAutoSelfRevive;

    bool isSwimmingNow = g_inWaterAutoSelfRevive;
    if (!isSwimmingNow && g_fnGetPawn && g_fnIsPawnSwimming) {
        uintptr_t ent = 0;
        uintptr_t h = GetLocalEntityHandle(bpComp, &ent);
        uintptr_t p = h ? g_fnGetPawn(reinterpret_cast<const uintptr_t*>(h)) : 0;
        isSwimmingNow = (p && g_fnIsPawnSwimming(p) != 0);
    }

    uint32_t preParticles = 0, prePartCap = 0;
    ReadParticleManagerCounts(preParticles, prePartCap);
    const uintptr_t preWpnEnt = GetEquippedBackpackWeaponEntity(bpComp);
    LogLine("[PerfAudit] PreStartSuper particles=%u/%u retired=%zu curWpn=0x%llX",
        preParticles, prePartCap, g_retiredAbilities.size(), static_cast<unsigned long long>(preWpnEnt));
    g_perfAuditStartSec    = startNow;
    g_perfAuditStage       = 1;
    g_perfFrames           = 0;
    g_perfDtSumSec         = 0.0;
    g_perfDtMaxSec         = 0.0;
    g_perfBpQpcSum         = 0;
    g_perfBpQpcMax         = 0;
    g_perfCanTriggerCalls  = 0;
    g_perfApplyDamageCalls = 0;
    g_perfApplyDamageQpcSum = 0;

    LogLine("[StartSuper] Enter bpComp=0x%llX equippedId=%llu wasActive=%u swim=%d autoWater=%d",
        static_cast<unsigned long long>(bpComp),
        static_cast<unsigned long long>(equippedId),
        static_cast<unsigned>(wasActive),
        isSwimmingNow ? 1 : 0,
        g_inWaterAutoSelfRevive ? 1 : 0);

    {
        struct ScopedFlag {
            bool& flag;
            bool prev;
            explicit ScopedFlag(bool& f) : flag(f), prev(f) { flag = true; }
            ~ScopedFlag() { flag = prev; }
        } guard(g_inLocalStartSuper);
        g_origStartSuper(bpComp);
    }

    TriggerSupremoComboEffects(bpComp, equippedId, wasActive != 0, isSwimmingNow, "StartSuper");
}

void InvokeLocalStartSuperOrRpc(uintptr_t bpComp, const char* tag) {
    bool netValid = false;
    bool isMaster = false;
    bool isReplica = false;
    QueryBackpackNetState(bpComp, netValid, isMaster, isReplica);
    g_activeBpIsCoopClient = supremo::ShouldInvokeStartSuperViaRpc(netValid, isMaster, isReplica);
    if (g_activeBpIsCoopClient && g_origTryStartSuper) {
        g_selfReviveStartSuperSec = NowSeconds();
        g_directReviveRequested = false;
        LogLine("[SelfRevive] Co-op client invoking TryStartSuper RPC (%s, bpComp=0x%llX)",
            tag ? tag : "?", static_cast<unsigned long long>(bpComp));
        g_origTryStartSuper(bpComp);
        return;
    }
    Detour_StartSuper(bpComp);
}

void __fastcall Detour_OnNetReplicatedSuperState(
    uintptr_t bpComp,
    float duration,
    uint8_t superActive,
    uint8_t bStarted,
    float arg5)
{
    if (superActive == 0 && bStarted == 0) {
        uint64_t stopEntId = 0;
        if (IsLocalBackpackComp(bpComp, &stopEntId)) {
            uint8_t prevActive = 0;
            float prevReady = 0.0f;
            hook::SafeRead(bpComp + kOff_Bp_SuperActive, prevActive);
            hook::SafeRead(bpComp + kOff_Bp_ReadyTime, prevReady);
            g_origOnNetReplicatedSuperState(bpComp, duration, superActive, bStarted, arg5);
            float postReady = 0.0f;
            hook::SafeRead(bpComp + kOff_Bp_ReadyTime, postReady);
            const double stopNow = NowSeconds();
            if (supremo::ShouldPreserveClientCooldownOnLateStopSync(
                    true, superActive, bStarted, prevActive == 0,
                    stopNow, g_lastClientManualCancelSec, prevReady, postReady))
            {
                hook::SafeWrite<float>(bpComp + kOff_Bp_ReadyTime, prevReady);
                LogLine("[NetStopSuper] Preserved client manual-cancel cooldown (postReady=%.2f -> prevReady=%.2f, age=%.2fs)",
                    postReady, prevReady, stopNow - g_lastClientManualCancelSec);
            }
            return;
        }
        g_origOnNetReplicatedSuperState(bpComp, duration, superActive, bStarted, arg5);
        return;
    }

    g_origOnNetReplicatedSuperState(bpComp, duration, superActive, bStarted, arg5);
    if (bStarted == 0 || superActive == 0) {
        return;
    }
    uint64_t entId = 0;
    if (!IsLocalBackpackComp(bpComp, &entId)) {
        return;
    }
    const double now = NowSeconds();
    if (!supremo::ShouldTriggerClientReplicatedSuper(true, superActive, bStarted, now, g_lastComboTriggerSec, g_inLocalStartSuper)) {
        return;
    }
    g_activeBpIsCoopClient = true;
    g_lastClientManualCancelSec = -100.0;
    if (bpComp != g_activeBpComp || entId != g_activeBpEntityId) {
        ClearRemoteBpCache();
        g_activeBpComp = bpComp;
        g_activeBpEntityId = entId;
        g_lastObservedEquippedId = 0;
        g_bpCompValidated = (bpComp != 0) && hook::IsWritableMemory(bpComp, 0x140);
    }
    RefreshPlayerCountersFromBackpack(bpComp);

    uint64_t equippedId = 0;
    hook::SafeRead(bpComp + kOff_Bp_DbRef, equippedId);

    bool isSwimmingNow = false;
    if (g_fnGetPawn && g_fnIsPawnSwimming) {
        uintptr_t ent = 0;
        uintptr_t h = GetLocalEntityHandle(bpComp, &ent);
        uintptr_t p = h ? g_fnGetPawn(reinterpret_cast<const uintptr_t*>(h)) : 0;
        isSwimmingNow = (p && g_fnIsPawnSwimming(p) != 0);
    }

    if (now >= g_animProtectUntilSec) {
        g_animProtectUntilSec = now + supremo::GetPostActivateAnimFallbackSeconds(equippedId);
    }
    g_superStartSec = now;
    g_prevCancelKeyDown = true;

    LogLine("[NetStartSuper] Replicated Super start on local client bpComp=0x%llX entId=0x%llX equippedId=%llu duration=%.2f swim=%d",
        static_cast<unsigned long long>(bpComp),
        static_cast<unsigned long long>(entId),
        static_cast<unsigned long long>(equippedId),
        duration,
        isSwimmingNow ? 1 : 0);

    TriggerSupremoComboEffects(bpComp, equippedId, false, isSwimmingNow, "NetClient");
}

void __fastcall Detour_TryStartSuper(uintptr_t bpComp) {
    if (!IsLocalBackpackComp(bpComp)) {
        g_origTryStartSuper(bpComp);
        return;
    }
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
    uint64_t entId = 0;
    if (!bpComp || !TryReadEntityIdFromWrapperPtrFast(bpComp + kOff_Bp_EntityWrapper, entId)) {
        if (!g_loggedRejectDiag) {
            g_loggedRejectDiag = true;
            LogLine("[Diag] BackpackUpdate wrapper read failed (bpComp=0x%llX)",
                static_cast<unsigned long long>(bpComp));
        }
        g_origBackpackUpdate(bpComp, dt);
        return;
    }
    if (bpComp != g_activeBpComp || entId != g_activeBpEntityId) {
        if (IsCachedRemoteBp(bpComp, entId)) {
            g_origBackpackUpdate(bpComp, dt);
            return;
        }
        bool canCacheRemote = false;
        if (!QueryIsLocalPlayerEntityId(entId, &canCacheRemote)) {
            if (canCacheRemote) {
                RecordRemoteBp(bpComp, entId);
            } else if (!g_loggedRejectDiag) {
                g_loggedRejectDiag = true;
                LogLine("[Diag] BackpackUpdate rejected before localMgr/playerSvc ready (bpComp=0x%llX, entId=0x%llX)",
                    static_cast<unsigned long long>(bpComp),
                    static_cast<unsigned long long>(entId));
            }
            g_origBackpackUpdate(bpComp, dt);
            return;
        }
    }

    const uint64_t bpQpcStart = ReadQpcTicks();
    const double now = NowSeconds();
    PollRetiredAbilities(now);

    bool justBound = false;
    if (bpComp != g_activeBpComp || entId != g_activeBpEntityId) {
        justBound = true;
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
                g_medicFirebombValidated = false;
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
            ResetPlayerCountersValidation();
            g_playerLifeStateFn = nullptr;
            g_prevLifeState = 0;
            g_pendingWaterSelfRevive = false;
            g_inWaterAutoSelfRevive = false;
            g_selfDamageImmuneUntilSec = 0.0;
            g_animProtectUntilSec = 0.0;
            ResetDownedWaterState();
            ResetPostReviveWatch();
        }
        ClearRemoteBpCache();
        g_activeBpComp = bpComp;
        g_activeBpEntityId = entId;
        g_lastObservedEquippedId = 0;
        g_lastClientManualCancelSec = -100.0;
        g_activeBpIsCoopClient = false;
        g_bpCompValidated = (bpComp != 0) && hook::IsWritableMemory(bpComp, 0x140);
        RefreshPlayerCountersFromBackpack(bpComp);
    } else if (g_playerCounters == 0 || !g_playerLifeStateFn) {
        RefreshPlayerCountersFromBackpack(bpComp);
    }
    const bool isFg = IsGameWindowForeground();
    CheckIniHotReload(isFg);

    uint64_t equippedId = 0;
    uint8_t isActiveByte = 0;
    if (g_bpCompValidated) {
        std::memcpy(&equippedId, reinterpret_cast<const void*>(bpComp + kOff_Bp_DbRef), sizeof(equippedId));
        std::memcpy(&isActiveByte, reinterpret_cast<const void*>(bpComp + kOff_Bp_SuperActive), sizeof(isActiveByte));
    } else {
        hook::SafeRead(bpComp + kOff_Bp_DbRef, equippedId);
        hook::SafeRead(bpComp + kOff_Bp_SuperActive, isActiveByte);
    }
    if (justBound || (equippedId != 0 && equippedId != g_lastObservedEquippedId)) {
        g_lastObservedEquippedId = equippedId;
        InspectAndHealBackpackPassive(bpComp, entId, equippedId, justBound ? "InitialBind" : "BackpackChanged");
    }
    bool superActive = (isActiveByte != 0);

    // 0. Execute deferred Water Auto-Self-Revive on safe BackpackUpdate stack (never enters ground-only CStateDown)
    if (g_pendingWaterSelfRevive) {
        g_pendingWaterSelfRevive = false;
        if (!superActive && g_cfg.enablePriorityOverride && g_cfg.overrideDrownAndSwim) {
            uintptr_t localEnt = 0;
            uintptr_t handle = GetLocalEntityHandle(bpComp, &localEnt);
            uintptr_t pawn = (handle && g_fnGetPawn)
                ? g_fnGetPawn(reinterpret_cast<const uintptr_t*>(handle))
                : 0;
            const bool hasSelfRevive = (pawn && g_fnHasBonusFlag && hook::IsReadableMemory(pawn + 0x18, sizeof(uintptr_t)))
                ? g_fnHasBonusFlag(pawn + 0x18, kBonusAttr_AllowSelfRevive)
                : false;
            const bool superReady = (handle && g_fnIsSuperReady)
                ? g_fnIsSuperReady(reinterpret_cast<const uintptr_t*>(handle))
                : false;
            if (hasSelfRevive && superReady) {
                RefillLocalPlayerOxygen(g_playerCounters, "WaterAutoSelfReviveActivate", true);
                LogLine("[SelfRevivePriority] Executing Water Auto-Self-Revive -> invoking StartSuper(bpComp=0x%llX, equippedId=%llu)",
                    static_cast<unsigned long long>(bpComp),
                    static_cast<unsigned long long>(equippedId));
                g_inWaterAutoSelfRevive = true;
                InvokeLocalStartSuperOrRpc(bpComp, "WaterAutoSelfRevive");
                g_inWaterAutoSelfRevive = false;
                // Safety heal if a non-Medic/Triador Self-Revive Supremo didn't grant instant overheal
                if (g_playerCounters) {
                    const float hpNow =
                        ReadHealthSubCounterValue(g_playerCounters, 0xF070) +
                        ReadHealthSubCounterValue(g_playerCounters, 0xF068) +
                        ReadHealthSubCounterValue(g_playerCounters, 0x48) +
                        ReadHealthSubCounterValue(g_playerCounters, 0xF078);
                    if (hpNow < 20.0f && g_fnAdrenalineActivate) {
                        InstantiateAndRunAbility(bpComp, supremo::kBpGladiador, g_fnAdrenalineActivate, false);
                    }
                }
                hook::SafeRead(bpComp + kOff_Bp_SuperActive, isActiveByte);
                superActive = (isActiveByte != 0);
            }
        }
    }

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
                bool readRayOk = false;
                if (g_medicFirebombValidated) {
                    std::memcpy(&rayId, reinterpret_cast<const void*>(g_medicFirebombAbility + 0x9C), sizeof(rayId));
                    readRayOk = true;
                } else {
                    readRayOk = hook::SafeRead(g_medicFirebombAbility + 0x9C, rayId);
                }
                if (readRayOk && rayId != -1) {
                    ScopedBackpackDbRefSwap swap(bpComp, supremo::kBpFurioso);
                    if (swap.active) g_fnFirebombUpdate(g_medicFirebombAbility, dt, bpComp);
                }
            }
        } else {
            CleanupMedicAuxAbilities(bpComp);
            LogLine("[MedicCombo] Aux abilities (EMP/Firebomb) finished and cleaned up");
        }
    }

    // 2. Track lifeState first so cancel input polling can be gated strictly to superActive || isDowned
    const uint32_t lifeState = GetLocalPlayerLifeState();
    const bool isDowned = (lifeState == 1);

    // 2a. Manual cancel check on second Supremo key press (or controller LB+RB)
    const int watchVk = (g_cfg.manualCancelKeyOverride != 0)
        ? g_cfg.manualCancelKeyOverride
        : (g_remappedSuperVk != 0 ? g_remappedSuperVk : (g_detectedSuperVk != 0 ? g_detectedSuperVk : 0x5A));
    const bool shouldPollInputs = isFg && (superActive || isDowned);
    const bool keyNowDown = shouldPollInputs && ((GetAsyncKeyState(watchVk) & 0x8000) != 0);
    const bool padNowDown = supremo::ShouldPollGamepadCancel(g_cfg, isFg, superActive, isDowned) &&
        IsGamepadCancelComboHeld(now);
    const bool keyEdge = keyNowDown && !g_prevCancelKeyDown;
    const bool padEdge = g_cfg.manualCancelGamepadCombo && padNowDown && !g_prevGamepadComboDown;
    const bool animProtected = IsManualCancelProtected(now);

    if (superActive && (keyEdge || padEdge) && animProtected) {
        LogLine("[ManualCancel] Key/pad edge ignored (protected: elapsed=%.2fs, salvoStage=%u, animLeft=%.2fs)",
            now - g_superStartSec,
            static_cast<unsigned>(g_medicSalvo.stage),
            std::max(0.0, g_animProtectUntilSec - now));
    }

    const bool doCancel = supremo::ShouldTriggerManualCancel(
        g_cfg, superActive, now - g_superStartSec,
        keyNowDown, g_prevCancelKeyDown, padNowDown, g_prevGamepadComboDown,
        animProtected);

    g_prevCancelKeyDown    = shouldPollInputs ? keyNowDown : false;
    g_prevGamepadComboDown = shouldPollInputs ? padNowDown : false;

    // 2b. Downed / deep-water Self-Revive state tracking & swimming stall fallback
    if (lifeState != g_prevLifeState) {
        const bool wasDowned = (g_prevLifeState == supremo::kLifeState_Downed);
        const bool nowDowned = (lifeState == supremo::kLifeState_Downed);
        if (wasDowned || nowDowned ||
            g_prevLifeState == supremo::kLifeState_Dead ||
            lifeState == supremo::kLifeState_Dead)
        {
            const double downedAge = (g_downedEnteredSec > 0.0) ? (now - g_downedEnteredSec) : 0.0;
            LogLine("[SelfRevive] lifeState transition %u -> %u (inWater=%d, downedAge=%.2fs)",
                g_prevLifeState, lifeState, g_downedInWater ? 1 : 0, downedAge);
        }
        if (wasDowned && !nowDowned) {
            if (supremo::IsAliveLifeState(lifeState) && g_downedInWater) {
                RefillLocalPlayerOxygen(g_playerCounters, "PostWaterRevive", false);
            }
            ResetDownedWaterState();
            if (supremo::IsAliveLifeState(lifeState)) {
                g_postReviveWatchUntilSec = now + 10.0;
                g_stuckDownedSinceSec     = 0.0;
                g_lastStuckRecoverySec    = 0.0;
                g_stuckRecoveryAttempts   = 0;
            } else {
                ResetPostReviveWatch();
            }
        }
        g_prevLifeState = lifeState;
    }

    bool knownInDownState = false;
    bool queriedDownStateThisFrame = false;

    if (g_cfg.enablePriorityOverride && isDowned) {
        uintptr_t localEnt = 0;
        uintptr_t handle = GetLocalEntityHandle(bpComp, &localEnt);
        uintptr_t pawn = (handle && g_fnGetPawn)
            ? g_fnGetPawn(reinterpret_cast<const uintptr_t*>(handle))
            : 0;
        const bool hasSelfRevive = (pawn && g_fnHasBonusFlag && hook::IsReadableMemory(pawn + 0x18, sizeof(uintptr_t)))
            ? g_fnHasBonusFlag(pawn + 0x18, kBonusAttr_AllowSelfRevive)
            : false;
        const bool superReady = (handle && g_fnIsSuperReady)
            ? g_fnIsSuperReady(reinterpret_cast<const uintptr_t*>(handle))
            : false;
        const bool swimming = (pawn && g_fnIsPawnSwimming)
            ? (g_fnIsPawnSwimming(pawn) != 0)
            : false;
        const bool isWaterOrSwim = g_downedInWater || swimming;

        uintptr_t sm = 0;
        if (pawn) {
            hook::SafeRead(pawn + 0xE8, sm);
        }
        const bool allow91 = (sm && g_fnIsActionAllowed) ? g_fnIsActionAllowed(sm, 0x91) : false;
        const bool allow81 = (sm && g_fnIsActionAllowed) ? g_fnIsActionAllowed(sm, 0x81) : false;
        const bool inDownState = (sm && g_fnIsInState) ? g_fnIsInState(sm, kStateTag_Down) : false;
        const bool inDownEntering = (sm && g_fnIsInState) ? g_fnIsInState(sm, kStateTag_DownEntering) : false;
        const bool inSuperState = (sm && g_fnIsInState) ? g_fnIsInState(sm, kStateTag_Super) : false;
        const bool has75 = (pawn && g_fnHasTrigger) ? g_fnHasTrigger(pawn, kTrigger_SelfReviveSuper) : false;
        knownInDownState = inDownState;
        queriedDownStateThisFrame = true;

        if (!superActive && hasSelfRevive && superReady) {
            if ((keyEdge || padEdge) && (g_downedSuperKeyPressSec == 0.0 || g_downedKeyWasEarlyUnready)) {
                if (g_downedSuperKeyPressSec == 0.0) {
                    g_downedSuperKeyPressSec = now;
                    g_downedKeyWasEarlyUnready = (inDownEntering || !allow91 || !allow81);
                    g_downedReadySinceSec = 0.0;
                }
                LogLine("[SelfRevive] Supremo key edge while Downed (inWater=%d, swim=%d, allow91=%d, allow81=%d, down=%d, downEnt=%d, inSuper=%d, has75=%d, early=%d)",
                    g_downedInWater ? 1 : 0, swimming ? 1 : 0,
                    allow91 ? 1 : 0, allow81 ? 1 : 0,
                    inDownState ? 1 : 0, inDownEntering ? 1 : 0,
                    inSuperState ? 1 : 0, has75 ? 1 : 0,
                    g_downedKeyWasEarlyUnready ? 1 : 0);
            }

            if (g_downedSuperKeyPressSec > 0.0 && !inDownEntering && allow81 && allow91 && g_downedReadySinceSec == 0.0) {
                g_downedReadySinceSec = now;
            }

            const auto downedAct = supremo::EvaluateDownedSelfReviveAction(
                isDowned, superActive, inSuperState, hasSelfRevive, superReady,
                isWaterOrSwim, inDownState, inDownEntering, allow81, allow91, has75,
                g_downedKeyWasEarlyUnready, g_downedSuperKeyPressSec, g_downedReadySinceSec, now);

            if (downedAct == supremo::DownedSelfReviveAction::PushVanillaSelfReviveTrigger) {
                if (pawn && g_fnPushTriggerBool) {
                    g_fnPushTriggerBool(pawn, kTrigger_SelfReviveSuper);
                    g_downedKeyWasEarlyUnready = false;
                    g_downedReadySinceSec = now;
                    LogLine("[SelfRevive] Knockdown settled -> cleanly pushed vanilla trigger 0x75 for buffered early Supremo press");
                }
            } else if (downedAct == supremo::DownedSelfReviveAction::TriggerStartSuperDirect) {
                g_downedSuperKeyPressSec = 0.0;
                g_downedKeyWasEarlyUnready = false;
                g_downedReadySinceSec = 0.0;
                if (pawn && g_fnClearTrigger) {
                    g_fnClearTrigger(pawn, kTrigger_SelfReviveSuper);
                }
                g_selfReviveInProgressUntilSec = std::max(g_selfReviveInProgressUntilSec, now + 6.0);
                g_downedInvulUntilSec = std::max(g_downedInvulUntilSec, now + 6.0);
                RefillLocalPlayerOxygen(g_playerCounters, isWaterOrSwim ? "WaterFallbackStartSuper" : "LandStallFallbackStartSuper", !isWaterOrSwim);
                LogLine("[SelfReviveFallback] Triggering direct StartSuper/RPC (inWater=%d, swim=%d, down=%d, downEnt=%d, inSuper=%d, had75=%d)",
                    g_downedInWater ? 1 : 0, swimming ? 1 : 0,
                    inDownState ? 1 : 0, inDownEntering ? 1 : 0,
                    inSuperState ? 1 : 0, has75 ? 1 : 0);
                InvokeLocalStartSuperOrRpc(bpComp, isWaterOrSwim ? "WaterFallback" : "LandStallFallback");
            }
        }

        if (supremo::ShouldInvokeDirectRequestReviveFallback(
                isDowned, inSuperState, inDownEntering, isWaterOrSwim,
                g_directReviveRequested, g_selfReviveStartSuperSec, now))
        {
            uintptr_t revSvc = GetLiveReviveService();
            if (revSvc && handle && g_fnRequestRevive) {
                g_directReviveRequested = true;
                if (pawn && g_fnClearTrigger) {
                    g_fnClearTrigger(pawn, kTrigger_SelfReviveSuper);
                }
                LogLine("[SelfReviveFallback] Still Downed 0.25s after StartSuper -> cleared 0x75 & invoking CReviveService::RequestRevive(0x%llX) directly (inWater=%d, swim=%d, had75=%d)",
                    static_cast<unsigned long long>(revSvc),
                    g_downedInWater ? 1 : 0, swimming ? 1 : 0, has75 ? 1 : 0);
                g_fnRequestRevive(revSvc,
                    reinterpret_cast<const uintptr_t*>(handle),
                    reinterpret_cast<const uintptr_t*>(handle));
            }
        }
    }

    // 2c. Cold-path watchdog: if lifeState is alive yet player remains trapped in CStateDown, recover cleanly
    if (g_postReviveWatchUntilSec > 0.0) {
        if (now >= g_postReviveWatchUntilSec || isDowned || lifeState == supremo::kLifeState_Dead) {
            ResetPostReviveWatch();
        } else {
            uintptr_t localEnt = 0;
            uintptr_t handle = GetLocalEntityHandle(bpComp, &localEnt);
            uintptr_t pawn = (handle && g_fnGetPawn)
                ? g_fnGetPawn(reinterpret_cast<const uintptr_t*>(handle))
                : 0;
            uintptr_t sm = 0;
            if (pawn) {
                hook::SafeRead(pawn + 0xE8, sm);
            }
            const bool inDownState = (sm && g_fnIsInState) ? g_fnIsInState(sm, kStateTag_Down) : false;
            const bool inDownEntering = (sm && g_fnIsInState) ? g_fnIsInState(sm, kStateTag_DownEntering) : false;
            const bool inSuperState = (sm && g_fnIsInState) ? g_fnIsInState(sm, kStateTag_Super) : false;
            knownInDownState = inDownState;
            queriedDownStateThisFrame = true;

            if (!inDownState) {
                ResetPostReviveWatch();
            } else if (!inDownEntering && !inSuperState) {
                if (g_stuckDownedSinceSec == 0.0) {
                    g_stuckDownedSinceSec = now;
                }
                if (supremo::ShouldTriggerStuckDownedRecovery(
                        lifeState, inDownState, inDownEntering, inSuperState,
                        g_stuckDownedSinceSec, g_lastStuckRecoverySec, g_stuckRecoveryAttempts, now))
                {
                    ++g_stuckRecoveryAttempts;
                    g_lastStuckRecoverySec = now;
                    const bool had75 = (pawn && g_fnHasTrigger) ? g_fnHasTrigger(pawn, kTrigger_SelfReviveSuper) : false;
                    if (pawn && g_fnClearTrigger) {
                        g_fnClearTrigger(pawn, kTrigger_SelfReviveSuper);
                    }
                    if (pawn && g_fnPushTriggerFloat) {
                        g_fnPushTriggerFloat(pawn, kTrigger_RevivePlayer, 0.0f);
                    }
                    LogLine("[SelfReviveRecovery] Alive but stuck in CStateDown -> cleared 0x75 (had=%d) & pushed 0x7A (attempt=%d/4, stuck=%.2fs)",
                        had75 ? 1 : 0, g_stuckRecoveryAttempts, now - g_stuckDownedSinceSec);
                }
            }
        }
    }

    if (doCancel) {
        PerformManualCancel(bpComp);
    } else if (superActive && supremo::NeedsAuxMedicAreaHeal(equippedId) && g_triadorMedicAbility && g_fnMedicUpdate) {
        // 3. Drive continuous Medic AreaHeal (40 HP/s + fire extinguish) while Triador or Furioso is active
        ScopedBackpackDbRefSwap swap(bpComp, supremo::kBpMedic);
        if (swap.active) {
            g_fnMedicUpdate(g_triadorMedicAbility, dt, bpComp);
        }
    }

    // 4. Drive live artillery burst & staged Exterminador rockets -> Fantasma poison salvo state machine for Medic
    DriveActiveArtilleryBurst(bpComp, dt, now);

    if (g_medicSalvo.stage != supremo::MedicSalvoStage::Idle) {
        if (!queriedDownStateThisFrame) {
            uintptr_t localEnt = 0;
            uintptr_t handle = GetLocalEntityHandle(bpComp, &localEnt);
            uintptr_t pawn = (handle && g_fnGetPawn)
                ? g_fnGetPawn(reinterpret_cast<const uintptr_t*>(handle))
                : 0;
            uintptr_t sm = 0;
            if (pawn) {
                hook::SafeRead(pawn + 0xE8, sm);
            }
            knownInDownState = (sm && g_fnIsInState) ? g_fnIsInState(sm, kStateTag_Down) : false;
        }
        if (knownInDownState) {
            // Defer backpack weapon equip while still inside CStateDown so state transition isn't disturbed
            g_medicSalvo.stageEnterSec = now;
        } else {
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
            g_medicSalvo, now, wpnReady, effectiveDelay,
            supremo::GetMedicSalvoStageTimeoutSeconds(g_activeBpIsCoopClient));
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
                StopArtilleryVfxBeforeRemove(bpComp, "BeforeEquipFantasma");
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
    }

    if (g_medicSalvo.stage == supremo::MedicSalvoStage::Idle &&
        g_tempWpnCleanupAtSec > 0.0 &&
        ((g_activeArtStrat == 0 && now >= g_tempWpnCleanupAtSec) || now >= (g_tempWpnCleanupAtSec + 3.0)))
    {
        CleanupTempBackpackWeapons(bpComp);
    }

    if (g_perfAuditStage != 0) {
        const uint64_t hookTicks = ReadQpcTicks() - bpQpcStart;
        ++g_perfFrames;
        const double dtd = (dt > 0.0f && dt < 5.0f) ? static_cast<double>(dt) : 0.0;
        g_perfDtSumSec += dtd;
        if (dtd > g_perfDtMaxSec) g_perfDtMaxSec = dtd;
        g_perfBpQpcSum += hookTicks;
        if (hookTicks > g_perfBpQpcMax) g_perfBpQpcMax = hookTicks;

        const double auditElapsed = now - g_perfAuditStartSec;
        const double targetElapsed = static_cast<double>(g_perfAuditStage) * 10.0;
        if (auditElapsed >= targetElapsed) {
            const uint32_t frames = (g_perfFrames > 0) ? g_perfFrames : 1;
            const double avgDtMs = (g_perfDtSumSec * 1000.0) / static_cast<double>(frames);
            const double maxDtMs = g_perfDtMaxSec * 1000.0;
            const double avgHookUs = static_cast<double>(g_perfBpQpcSum) * g_qpcFreqUsInv / static_cast<double>(frames);
            const double maxHookUs = static_cast<double>(g_perfBpQpcMax) * g_qpcFreqUsInv;
            uint32_t pNonNull = 0, pCap = 0;
            ReadParticleManagerCounts(pNonNull, pCap);
            const uintptr_t curWpn = GetEquippedBackpackWeaponEntity(bpComp);
            const double avgApplyDmgUs = (g_perfApplyDamageCalls > 0)
                ? (static_cast<double>(g_perfApplyDamageQpcSum) * g_qpcFreqUsInv / static_cast<double>(g_perfApplyDamageCalls))
                : 0.0;
            const uint32_t fgChecks = g_perfFishGridChecks.exchange(0, std::memory_order_relaxed);
            const uint32_t fgRepairs = g_perfFishGridRepairs.exchange(0, std::memory_order_relaxed);
            LogLine("[PerfAudit] +%.0fs frames=%u avg_dt=%.2fms max_dt=%.2fms bpHook_avg=%.1fus bpHook_max=%.1fus canTrig=%u applyDmg=%u(%.2fus) fishGrid=%u(rep=%u) particles=%u/%u retired=%zu superActive=%d curWpn=0x%llX",
                auditElapsed, g_perfFrames, avgDtMs, maxDtMs, avgHookUs, maxHookUs,
                g_perfCanTriggerCalls, g_perfApplyDamageCalls, avgApplyDmgUs, fgChecks, fgRepairs, pNonNull, pCap, g_retiredAbilities.size(),
                superActive ? 1 : 0, static_cast<unsigned long long>(curWpn));
            g_perfFrames = 0;
            g_perfDtSumSec = 0.0;
            g_perfDtMaxSec = 0.0;
            g_perfBpQpcSum = 0;
            g_perfBpQpcMax = 0;
            g_perfCanTriggerCalls = 0;
            g_perfApplyDamageCalls = 0;
            g_perfApplyDamageQpcSum = 0;
            if (g_perfAuditStage >= 3) {
                g_perfAuditStage = 0;
            } else {
                ++g_perfAuditStage;
            }
        }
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
    if (reviveSvc != g_syncedReviveService) {
        SyncReviveServiceLiveValues(reviveSvc);
        g_syncedReviveService = reviveSvc;
    }

    const bool vanillaCan = g_origCanWaitForRevive(reviveSvc, targetHandle, isSuicide, stimInfo);
    if (vanillaCan || !g_cfg.enablePriorityOverride || !targetHandle) {
        return vanillaCan;
    }
    if (!IsLocalEntityHandleFast(targetHandle)) {
        return false;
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
    ReadCachedFatalHashes(fall2Hash, fire1Hash, fire2Hash, drownHash);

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

bool __fastcall Detour_IsTargetInDeepWater(uintptr_t reviveSvc, const uintptr_t* targetHandleByValue) {
    if (reviveSvc) {
        g_reviveService = reviveSvc;
    }

    bool shouldSuppress = false;
    bool dbgReady = false;
    bool dbgActive = false;
    bool dbgInProg = false;
    if (g_cfg.enablePriorityOverride && g_cfg.overrideDrownAndSwim && targetHandleByValue &&
        g_fnGetPawn && g_fnHasBonusFlag && g_fnIsSuperReady &&
        IsLocalEntityHandleFast(targetHandleByValue))
    {
        // IMPORTANT: inspect targetHandleByValue BEFORE calling g_origIsTargetInDeepWater,
        // because 0x1beffd0 consumes/releases the by-value CEntityHandle refcount before returning.
        uintptr_t wrapper = 0;
        uintptr_t entity = 0;
        if (hook::SafeRead(reinterpret_cast<uintptr_t>(targetHandleByValue), wrapper) &&
            wrapper && hook::IsReadableMemory(wrapper, 0x10) &&
            hook::SafeRead(wrapper + 0x08, entity) && entity)
        {
            const uintptr_t pawn = g_fnGetPawn(targetHandleByValue);
            if (pawn && hook::IsReadableMemory(pawn + 0x18, sizeof(uintptr_t))) {
                const bool hasSelfRevive = g_fnHasBonusFlag(pawn + 0x18, kBonusAttr_AllowSelfRevive);
                const bool superReady = g_fnIsSuperReady(targetHandleByValue);
                uintptr_t localEnt = 0;
                const bool isLocal = (g_activeBpComp && GetLocalEntityHandle(g_activeBpComp, &localEnt) != 0 && entity == localEnt);
                uint8_t activeByte = 0;
                if (isLocal && g_activeBpComp) {
                    hook::SafeRead(g_activeBpComp + kOff_Bp_SuperActive, activeByte);
                }
                const double now = NowSeconds();
                const bool superActive = isLocal && (activeByte != 0);
                const bool inProg = isLocal && (now < g_selfReviveInProgressUntilSec || now < g_animProtectUntilSec);
                shouldSuppress = supremo::ShouldSuppressDeepWaterReviveKill(
                    g_cfg, hasSelfRevive, superReady, superActive, inProg);
                dbgReady = superReady;
                dbgActive = superActive;
                dbgInProg = inProg;
            }
        }
    }

    // ALWAYS call original so the by-value handle refcount is properly released.
    const bool vanillaInWater = g_origIsTargetInDeepWater(reviveSvc, targetHandleByValue);
    if (vanillaInWater && shouldSuppress) {
        if (!g_loggedWaterSuppress) {
            g_loggedWaterSuppress = true;
            LogLine("[SelfRevivePriority] Suppressed deep-water/swimming revive abort (0x1beffd0 -> false, ready=%d, active=%d, inProg=%d)",
                dbgReady ? 1 : 0, dbgActive ? 1 : 0, dbgInProg ? 1 : 0);
        }
        return false;
    }
    return vanillaInWater;
}

bool __fastcall Detour_CanTriggerSuper(uintptr_t bpComp) {
    if (g_perfAuditStage != 0) {
        ++g_perfCanTriggerCalls;
    }
    const bool vanillaCan = g_origCanTriggerSuper(bpComp);
    if (vanillaCan || !g_cfg.enablePriorityOverride || !bpComp || bpComp != g_activeBpComp) {
        return vanillaCan;
    }
    if (g_prevLifeState != 1) {
        return false;
    }
    const bool isDowned = (GetLocalPlayerLifeState() == 1);
    if (!isDowned) {
        return false;
    }

    uintptr_t localEnt = 0;
    uintptr_t handle = GetLocalEntityHandle(bpComp, &localEnt);
    if (!handle || !g_fnGetPawn || !g_fnHasBonusFlag || !g_fnIsSuperReady) {
        return false;
    }
    const uintptr_t pawn = g_fnGetPawn(reinterpret_cast<const uintptr_t*>(handle));
    if (!pawn || !hook::IsReadableMemory(pawn + 0x18, sizeof(uintptr_t))) {
        return false;
    }
    const bool hasSelfRevive = g_fnHasBonusFlag(pawn + 0x18, kBonusAttr_AllowSelfRevive);
    const bool superReady = g_fnIsSuperReady(reinterpret_cast<const uintptr_t*>(handle));
    const bool swim = (g_fnIsPawnSwimming && g_fnIsPawnSwimming(pawn) != 0);
    const bool isWaterOrSwim = g_downedInWater || swim;
    uintptr_t sm = 0;
    hook::SafeRead(pawn + 0xE8, sm);
    const bool inDownEntering = (sm && g_fnIsInState) ? g_fnIsInState(sm, kStateTag_DownEntering) : false;
    const bool allow81 = (sm && g_fnIsActionAllowed) ? g_fnIsActionAllowed(sm, 0x81) : false;
    const bool allow91 = (sm && g_fnIsActionAllowed) ? g_fnIsActionAllowed(sm, 0x91) : false;
    if (supremo::ShouldOverrideCanTriggerSuperWhenDowned(
            g_cfg, isDowned, hasSelfRevive, superReady, isWaterOrSwim, inDownEntering, allow81, allow91))
    {
        if (!g_loggedCanTriggerOverride) {
            g_loggedCanTriggerOverride = true;
            const int in28 = (sm && g_fnIsInState) ? (g_fnIsInState(sm, 0x28) ? 1 : 0) : -1;
            int b5 = -1;
            uintptr_t p2ae8 = 0;
            uint8_t flagB5 = 0;
            if (hook::SafeRead(pawn + 0x2AE8, p2ae8) && p2ae8 && hook::SafeRead(p2ae8 + 0xC50 + 0xB5, flagB5)) {
                b5 = flagB5 ? 1 : 0;
            }
            LogLine("[SelfRevivePriority] Overrode CanTriggerSuper -> true while Downed (swim=%d, downEnt=%d, allow81=%d, allow91=%d, in28=%d, b5=%d)",
                swim ? 1 : 0, inDownEntering ? 1 : 0, allow81 ? 1 : 0, allow91 ? 1 : 0, in28, b5);
        }
        return true;
    }
    return false;
}

void __fastcall Detour_ManageDeathOrDown(uintptr_t countersComp, uintptr_t stimInfo, uint64_t a3, uint64_t a4) {
    if (g_activeBpComp && g_playerCounters == 0) {
        RefreshPlayerCountersFromBackpack(g_activeBpComp);
    }
    const bool isLocalPlayer = (countersComp != 0 && g_playerCounters != 0 && countersComp == g_playerCounters);

    // Intercept vehicle / in-vehicle instant death stim flags (+0x68 == 0x32 or 0x35) when Self-Revive is ready
    uint32_t savedStimType = 0;
    bool patchedVehicleStim = false;
    if (isLocalPlayer && g_cfg.enablePriorityOverride && g_cfg.overrideVehicle && stimInfo && hook::IsReadableMemory(stimInfo + 0x68, 4)) {
        hook::SafeRead(stimInfo + 0x68, savedStimType);
        const uint32_t stimHash = ReadDamageInfoStimHash(stimInfo);
        if ((savedStimType == 0x32 || savedStimType == 0x35) && !supremo::IsAlwaysFatalStimHash(stimHash) && g_activeBpComp) {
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
                LogLine("[SelfRevivePriority] Cleared stim+0x68 (0x%02X Vehicle bypass) for Self-Revive", savedStimType);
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
                const uint32_t stimHash = ReadDamageInfoStimHash(stimInfo);
                uint32_t drownHash = 0;
                if (g_addr_Global_Drown) hook::SafeRead(g_addr_Global_Drown, drownHash);

                bool swimming = false;
                if (g_activeBpComp && g_fnGetPawn && g_fnIsPawnSwimming) {
                    uintptr_t ent = 0;
                    uintptr_t handle = GetLocalEntityHandle(g_activeBpComp, &ent);
                    const uintptr_t pawn = handle ? g_fnGetPawn(reinterpret_cast<const uintptr_t*>(handle)) : 0;
                    swimming = (pawn && g_fnIsPawnSwimming(pawn) != 0);
                }
                const bool isDrownStim = (stimHash != 0 && drownHash != 0 && stimHash == drownHash);

                ResetDownedWaterState();
                g_downedEnteredSec = NowSeconds();
                g_downedInWater = (swimming || isDrownStim);

                if (g_cfg.downedInvulSeconds > 0.0f) {
                    g_downedInvulUntilSec = NowSeconds() + static_cast<double>(g_cfg.downedInvulSeconds);
                }
                if (g_cfg.autoExtinguishFireWhenDowned) {
                    TriggerInstantExtinguish(countersComp);
                }
                if (g_cfg.enablePriorityOverride && g_cfg.overrideDrownAndSwim && (g_downedInWater || swimming)) {
                    RefillLocalPlayerOxygen(countersComp, "EnteredDownedInWater", false);
                } else {
                    RefillLocalPlayerOxygen(countersComp, "EnteredDownedLowO2", true);
                }
                LogLine("[SelfRevivePriority] Player entered Downed state -> %.1fs downed invul armed (inWater=%d, swim=%d, stim=0x%08X)",
                    g_cfg.downedInvulSeconds, g_downedInWater ? 1 : 0, swimming ? 1 : 0, stimHash);
            }
        }
    }
}

float __fastcall Detour_HandleDamageStim(uintptr_t countersComp, uintptr_t stimInfo, uint8_t bBypassInvul, float a4) {
    if (countersComp && countersComp == g_playerCounters &&
        (g_downedInvulUntilSec > 0.0 || g_selfDamageImmuneUntilSec > 0.0))
    {
        const double now = NowSeconds();
        if (now < g_downedInvulUntilSec || now < g_selfDamageImmuneUntilSec) {
            const uint32_t stimHash = ReadDamageStimHash(stimInfo);
            if (!supremo::IsAlwaysFatalStimHash(stimHash)) {
                return 0.0f;
            }
        }
    }
    return g_origHandleDamageStim(countersComp, stimInfo, bBypassInvul, a4);
}

void __fastcall Detour_SetIsDead(uintptr_t countersComp, uintptr_t stimInfo, uint8_t bForce) {
    if (g_activeBpComp && g_playerCounters == 0) {
        RefreshPlayerCountersFromBackpack(g_activeBpComp);
    }
    if (countersComp == 0 || countersComp != g_playerCounters) {
        g_origSetIsDead(countersComp, stimInfo, bForce);
        return;
    }

    const uint32_t lifeState = GetLocalPlayerLifeState();
    const uint32_t stimHash = ReadDamageStimHash(stimInfo);
    const bool isAlwaysFatal = supremo::IsAlwaysFatalStimHash(stimHash);
    const bool isNullStim = (stimInfo == 0);
    const double now = NowSeconds();

    if (lifeState == supremo::kLifeState_Downed) {
        bool hasSelfRevive = false;
        bool superReady = false;
        bool superActive = false;
        if (g_activeBpComp) {
            uintptr_t localEnt = 0;
            uintptr_t handle = GetLocalEntityHandle(g_activeBpComp, &localEnt);
            if (handle && g_fnGetPawn && g_fnHasBonusFlag && g_fnIsSuperReady) {
                const uintptr_t pawn = g_fnGetPawn(reinterpret_cast<const uintptr_t*>(handle));
                if (pawn && hook::IsReadableMemory(pawn + 0x18, sizeof(uintptr_t))) {
                    hasSelfRevive = g_fnHasBonusFlag(pawn + 0x18, kBonusAttr_AllowSelfRevive);
                }
                superReady = g_fnIsSuperReady(reinterpret_cast<const uintptr_t*>(handle));
            }
            uint8_t activeByte = 0;
            hook::SafeRead(g_activeBpComp + kOff_Bp_SuperActive, activeByte);
            superActive = (activeByte != 0);
        }
        const bool inProg = (now < g_selfReviveInProgressUntilSec || now < g_animProtectUntilSec);
        const bool inInvul = (now < g_downedInvulUntilSec);

        if (supremo::ShouldBlockSetIsDeadWhenDowned(
                g_cfg, lifeState, isNullStim, bForce, isAlwaysFatal,
                hasSelfRevive, superReady, superActive, inProg, inInvul))
        {
            if (!g_loggedSetIsDeadBlock) {
                g_loggedSetIsDeadBlock = true;
                LogLine("[SelfRevivePriority] Blocked SetIsDead(0x1760c20) while Downed (lifeState=%u, nullStim=%d, bForce=%u, stimHash=0x%08X, ready=%d, active=%d, inProg=%d, invul=%d)",
                    lifeState, isNullStim ? 1 : 0, static_cast<unsigned>(bForce), stimHash,
                    superReady ? 1 : 0, superActive ? 1 : 0, inProg ? 1 : 0, inInvul ? 1 : 0);
            }
            return;
        }
    }

    LogLine("[SelfRevive] SetIsDead pass-through (lifeState=%u, bForce=%u, stimPtr=0x%llX, stimHash=0x%08X)",
        lifeState, static_cast<unsigned>(bForce), static_cast<unsigned long long>(stimInfo), stimHash);
    g_origSetIsDead(countersComp, stimInfo, bForce);
}

void __fastcall Detour_ApplyDamage(uintptr_t countersComp, float amount, uintptr_t stimInfo) {
    // Never interfere with heals / revive restorations (amount <= 0) or when override is disabled
    if (amount <= 0.0f || !g_cfg.enablePriorityOverride) {
        g_origApplyDamage(countersComp, amount, stimInfo);
        return;
    }
    if (g_activeBpComp && g_playerCounters == 0) {
        RefreshPlayerCountersFromBackpack(g_activeBpComp);
    }
    if (countersComp == 0 || countersComp != g_playerCounters) {
        g_origApplyDamage(countersComp, amount, stimInfo);
        return;
    }

    const bool auditActive = (g_perfAuditStage != 0);
    const uint64_t adQpcStart = auditActive ? ReadQpcTicks() : 0;
    auto recordAudit = [&]() {
        if (auditActive) {
            ++g_perfApplyDamageCalls;
            g_perfApplyDamageQpcSum += (ReadQpcTicks() - adQpcStart);
        }
    };

    const uint32_t lifeState = GetLocalPlayerLifeState();
    if (supremo::IsAliveLifeState(lifeState)) {
        // Zero-syscall steady-state fast path for alive/critical non-lethal hits / overheal decay
        const float aliveHealthTotal =
            ReadHealthSubCounterValue(countersComp, 0xF070, 0) +
            ReadHealthSubCounterValue(countersComp, 0xF068, 1) +
            ReadHealthSubCounterValue(countersComp, 0x48,   2) +
            ReadHealthSubCounterValue(countersComp, 0xF078, 3);
        if (!(aliveHealthTotal > 0.0f && amount >= aliveHealthTotal)) {
            recordAudit();
            g_origApplyDamage(countersComp, amount, stimInfo);
            return;
        }

        const uint32_t stimHash = ReadDamageStimHash(stimInfo);
        const bool isAlwaysFatal = supremo::IsAlwaysFatalStimHash(stimHash);
        const float downedHealthPool = ReadHealthSubCounterValue(countersComp, 0xF080, 4);

        bool hasSelfRevive = false;
        bool superReady = false;
        bool hasPawn = false;
        bool swimming = false;
        supremo::ReviveStimCause cause = supremo::ReviveStimCause::Other;

        if (!isAlwaysFatal && g_activeBpComp) {
            uintptr_t localEnt = 0;
            uintptr_t handle = GetLocalEntityHandle(g_activeBpComp, &localEnt);
            if (handle && g_fnGetPawn && g_fnHasBonusFlag && g_fnIsSuperReady) {
                const uintptr_t pawn = g_fnGetPawn(reinterpret_cast<const uintptr_t*>(handle));
                if (pawn && hook::IsReadableMemory(pawn + 0x18, sizeof(uintptr_t))) {
                    hasPawn = true;
                    hasSelfRevive = g_fnHasBonusFlag(pawn + 0x18, kBonusAttr_AllowSelfRevive);
                }
                superReady = g_fnIsSuperReady(reinterpret_cast<const uintptr_t*>(handle));
                const bool inVehicle = (pawn && g_fnGetPawnVehicle) ? (g_fnGetPawnVehicle(pawn) != 0) : false;
                swimming = (pawn && g_fnIsPawnSwimming) ? (g_fnIsPawnSwimming(pawn) != 0) : false;
                uint32_t fall2Hash = 0, fire1Hash = 0, fire2Hash = 0, drownHash = 0;
                ReadCachedFatalHashes(fall2Hash, fire1Hash, fire2Hash, drownHash);
                cause = supremo::ClassifyFatalContext(
                    stimHash, 0, inVehicle, swimming, false, false,
                    fall2Hash, fire1Hash, fire2Hash, drownHash);
            }
        }

        bool blocked = false;
        bool clamped = false;
        bool waterAutoSelfRevive = false;
        const float finalAmount = supremo::ComputeClampedApplyDamage(
            g_cfg, lifeState, amount, aliveHealthTotal, downedHealthPool,
            isAlwaysFatal, hasSelfRevive, superReady, hasPawn, cause,
            false, false, &blocked, &clamped, swimming, &waterAutoSelfRevive);

        if (waterAutoSelfRevive) {
            const double now = NowSeconds();
            RefillLocalPlayerOxygen(countersComp, "WaterAutoSelfRevive", false);
            const double invulDur = std::max<double>(static_cast<double>(g_cfg.postReviveInvulSeconds), 2.0);
            g_downedInvulUntilSec = std::max(g_downedInvulUntilSec, now + invulDur);
            g_pendingWaterSelfRevive = true;
            LogLine("[SelfRevivePriority] Water auto-self-revive triggered! Clamped lethal swimming damage (%.1f -> %.2f, leaving 1.0 HP, alive=%.1f, cause=%u, stim=0x%08X) -> scheduling StartSuper",
                amount, finalAmount, aliveHealthTotal, static_cast<unsigned>(cause), stimHash);
            recordAudit();
            g_origApplyDamage(countersComp, finalAmount, stimInfo);
            return;
        }
        if (clamped) {
            LogLine("[SelfRevivePriority] Clamped overkill ApplyDamage (%.1f -> %.2f, alive=%.1f, downedPool=%.1f, cause=%u, stim=0x%08X)",
                amount, finalAmount, aliveHealthTotal, downedHealthPool, static_cast<unsigned>(cause), stimHash);
            recordAudit();
            g_origApplyDamage(countersComp, finalAmount, stimInfo);
            return;
        }
        recordAudit();
        g_origApplyDamage(countersComp, amount, stimInfo);
        return;
    }

    if (lifeState == supremo::kLifeState_Downed) {
        const uint32_t stimHash = ReadDamageStimHash(stimInfo);
        const bool isAlwaysFatal = supremo::IsAlwaysFatalStimHash(stimHash);
        const double now = NowSeconds();
        const bool inInvul = (now < g_downedInvulUntilSec);
        const bool inProg = (now < g_selfReviveInProgressUntilSec || now < g_animProtectUntilSec);
        bool blocked = false;
        bool clamped = false;
        bool waterAutoSelfRevive = false;
        (void)supremo::ComputeClampedApplyDamage(
            g_cfg, lifeState, amount, 0.0f, 0.0f,
            isAlwaysFatal, false, false, false, supremo::ReviveStimCause::Other,
            inInvul, inProg, &blocked, &clamped, false, &waterAutoSelfRevive);

        if (blocked) {
            if (!g_loggedApplyDamageBlock) {
                g_loggedApplyDamageBlock = true;
                LogLine("[SelfRevivePriority] Blocked ApplyDamage(0x16b3e90) while Downed (lifeState=%u, amount=%.1f, stim=0x%08X, invul=%d, inProg=%d)",
                    lifeState, amount, stimHash, inInvul ? 1 : 0, inProg ? 1 : 0);
            }
            recordAudit();
            return;
        }
    }

    recordAudit();
    g_origApplyDamage(countersComp, amount, stimInfo);
}

void __fastcall Detour_HunterVisionDeactivate(uintptr_t ability, uintptr_t bpComp) {
    uintptr_t wpnComp = 0;
    bool isLaVarita = false;
    uint8_t modeBefore = 1;
    uint32_t ammoBefore = 0;
    uint32_t magCapBefore = 0;

    if (g_cfg.enableTriadorEnhancement &&
        g_cfg.triadorPreserveLaVaritaAmmo &&
        ability && bpComp &&
        g_fnGetHunterVisionWpnItemId &&
        g_fnGetWpnCompByItemId &&
        IsLocalBackpackComp(bpComp))
    {
        const uintptr_t ownerHandlePtr = bpComp + kOff_Bp_EntityWrapper;
        const uint64_t itemId = g_fnGetHunterVisionWpnItemId(ability, ownerHandlePtr);
        wpnComp = g_fnGetWpnCompByItemId(ownerHandlePtr, itemId);
        if (wpnComp && hook::IsReadableMemory(wpnComp, 0x1A8)) {
            uintptr_t props = 0;
            hook::SafeRead(wpnComp + 0x168, props);
            uint32_t altTriggerType = 0;
            if (props && hook::IsReadableMemory(props + 0x610, sizeof(uint32_t))) {
                hook::SafeRead(props + 0x610, altTriggerType);
            }
            if (altTriggerType == 1U) {
                isLaVarita = true;
                hook::SafeRead(wpnComp + 0x195, modeBefore);
                uint32_t clipBefore = 0;
                uint32_t pendingBefore = 0;
                hook::SafeRead(wpnComp + 0x17C, clipBefore);
                hook::SafeRead(wpnComp + 0x188, pendingBefore);
                magCapBefore = g_fnGetMagCapacity ? g_fnGetMagCapacity(wpnComp, 0) : 0U;
                const uint32_t maxReasonable = (magCapBefore > 0U) ? magCapBefore : 256U;
                const uint32_t safePendingBefore = (pendingBefore <= maxReasonable) ? pendingBefore : 0U;
                ammoBefore = (clipBefore >= safePendingBefore) ? clipBefore : safePendingBefore;
            }
        }
    }

    g_origHunterVisionDeactivate(ability, bpComp);

    if (isLaVarita && wpnComp && modeBefore == 0U && ammoBefore > 0U && hook::IsReadableMemory(wpnComp, 0x1A8)) {
        uint8_t modeAfter = 0;
        uint8_t isEquippedAfter = 0;
        uint32_t clipAfter = 0;
        uint32_t pendingAfter = 0;
        hook::SafeRead(wpnComp + 0x195, modeAfter);
        hook::SafeRead(wpnComp + 0xE5, isEquippedAfter);
        hook::SafeRead(wpnComp + 0x17C, clipAfter);
        hook::SafeRead(wpnComp + 0x188, pendingAfter);

        const uint32_t magCapAfter = g_fnGetMagCapacity ? g_fnGetMagCapacity(wpnComp, 0) : magCapBefore;
        const uint32_t maxReasonable = (magCapAfter > 0U) ? magCapAfter : 256U;
        const uint32_t safePendingAfter = (pendingAfter <= maxReasonable) ? pendingAfter : 0U;
        const uint32_t ammoAfter = (isEquippedAfter != 0U)
            ? clipAfter
            : ((clipAfter >= safePendingAfter) ? clipAfter : safePendingAfter);

        const uint32_t restore = supremo::ComputePreservedLaVaritaAmmo(
            g_cfg, true, true, modeBefore, modeAfter, ammoBefore, ammoAfter, magCapAfter);
        if (restore > 0U) {
            if (isEquippedAfter != 0U) {
                if (g_fnSetAmmoInClip) {
                    g_fnSetAmmoInClip(wpnComp, restore);
                }
                // Mirror SwitchFireMode (0x284C610..0x284C624) when transitioning from empty clip
                if (clipAfter == 0U) {
                    uintptr_t fireStrat = 0;
                    if (hook::SafeRead(wpnComp + 0x198, fireStrat) &&
                        fireStrat &&
                        hook::IsReadableMemory(fireStrat, sizeof(uintptr_t)))
                    {
                        uintptr_t vt = 0;
                        if (hook::SafeRead(fireStrat, vt) &&
                            vt &&
                            hook::IsReadableMemory(vt + 0x1C0, sizeof(uintptr_t)))
                        {
                            uintptr_t fnOnAmmo = 0;
                            if (hook::SafeRead(vt + 0x1C0, fnOnAmmo) &&
                                symres::InCodeRange(g_gameView, fnOnAmmo, 1))
                            {
                                reinterpret_cast<void(__fastcall*)(uintptr_t)>(fnOnAmmo)(fireStrat);
                            }
                        }
                    }
                }
            } else {
                // La Varita holstered when Triador expired (mirror SwitchFireMode 0x284C627)
                hook::SafeWrite<uint32_t>(wpnComp + 0x188, restore);
                hook::SafeWrite<uint8_t>(wpnComp + 0x12D, 1);
            }
            LogLine("[TriadorEnh] Preserved La Varita ammo after HunterVision end (equipped=%u, before=%u, after=%u -> restored=%u, cap=%u)",
                static_cast<unsigned>(isEquippedAfter),
                ammoBefore, ammoAfter, restore, magCapAfter);
        }
    }
}

bool RepairFishingRodGridIfNeeded(uintptr_t grid, const char* source) {
    // Fast Path (99.9%+ calls): 0 syscalls, 0 locks, single L1 read
    if (!g_cfg.autoRepairFishingRodSlots || !IsLikelyUserPtr(grid)) {
        return false;
    }
    g_perfFishGridChecks.fetch_add(1, std::memory_order_relaxed);

    constexpr uintptr_t kOff_GridDescRefId  = 0xA80;
    constexpr uintptr_t kColStride          = 0x180;
    constexpr uintptr_t kOff_Elem0ChoiceIdx = 0x1C;
    constexpr uintptr_t kOff_ColDescRefId   = 0x148;

    const uint64_t gridDescId = *reinterpret_cast<const uint64_t*>(grid + kOff_GridDescRefId);
    if (gridDescId != supremo::kGearGridFishingRod) {
        return false;
    }

    // Cold Path: only Fishing Rod grids reach here
    uint32_t brokenMask = 0;
    uint64_t oldColIds[7]{};
    for (uint32_t colIdx = 3; colIdx <= 6; ++colIdx) {
        const uintptr_t colBase = grid + static_cast<uintptr_t>(colIdx) * kColStride;
        const uint64_t colDescId = *reinterpret_cast<const uint64_t*>(colBase + kOff_ColDescRefId);
        const int32_t choiceIdx = *reinterpret_cast<const int32_t*>(colBase + kOff_Elem0ChoiceIdx);
        oldColIds[colIdx] = colDescId;
        if (supremo::ShouldResetFishingRodModColumn(gridDescId, true, colIdx, colDescId, choiceIdx)) {
            brokenMask |= (1U << colIdx);
        }
    }
    if (brokenMask == 0) {
        return false; // already healthy: 0 writes, 0 syscalls, 0 logs
    }
    if (!g_fnGearGridClearColumn || !g_fnGearGridInitOrReconcile) {
        return false;
    }
    if (!hook::IsWritableMemory(grid, 0xA90)) {
        return false; // single coalesced check for entire grid region
    }

    for (uint32_t colIdx = 3; colIdx <= 6; ++colIdx) {
        if ((brokenMask & (1U << colIdx)) == 0) continue;
        const uintptr_t colBase = grid + static_cast<uintptr_t>(colIdx) * kColStride;
        if (oldColIds[colIdx] != 0ULL) {
            g_fnGearGridClearColumn(colBase);
        }
        *reinterpret_cast<int32_t*>(colBase + kOff_Elem0ChoiceIdx) = -1;
    }

    alignas(16) uint8_t initParams[0x48]{};
    *reinterpret_cast<uint32_t*>(initParams + 0x30) = 4U; // satisfies column/element minRank checks (read-only)
    initParams[0x35] = 1;                                 // bKeepExistingColumns = true (preserve top row 0..2)

    g_fnGearGridInitOrReconcile(grid, grid + kOff_GridDescRefId, 0x12345678U, reinterpret_cast<uintptr_t>(initParams));

    uint32_t rebuiltCount = 0;
    for (uint32_t colIdx = 3; colIdx <= 6; ++colIdx) {
        if ((brokenMask & (1U << colIdx)) == 0) continue;
        const uintptr_t colBase = grid + static_cast<uintptr_t>(colIdx) * kColStride;
        const uint64_t newColDescId = *reinterpret_cast<const uint64_t*>(colBase + kOff_ColDescRefId);
        const int32_t newChoiceIdx = *reinterpret_cast<const int32_t*>(colBase + kOff_Elem0ChoiceIdx);
        if (newColDescId != 0ULL && newChoiceIdx >= 0) {
            ++rebuiltCount;
        }
    }
    if (rebuiltCount == 0) {
        // E.g. vanilla 3-slot fishing rod without ExpandedWeaponAndSupremoSlots.a3 installed: stay silent
        return false;
    }

    g_perfFishGridRepairs.fetch_add(1, std::memory_order_relaxed);
    const uint32_t logIdx = g_fishFixLogCount.fetch_add(1, std::memory_order_relaxed);
    const double now = NowSeconds();
    const double lastLog = g_lastFishFixLogSec.load(std::memory_order_relaxed);
    if (logIdx < 16U || (now - lastLog) >= 5.0) {
        g_lastFishFixLogSec.store(now, std::memory_order_relaxed);
        LogLine("[FishingRodFix] Repaired %u slot(s) via %s (mask=0x%X, cols 3..6 rebuilt)",
            rebuiltCount, source, brokenMask);
    }
    return true;
}

bool __fastcall Detour_CRpgGearGrid_ValidateGridDesc(uintptr_t grid, uintptr_t outErrStr) {
    RepairFishingRodGridIfNeeded(grid, "SaveLoad");
    return g_origGearGridValidateDesc(grid, outErrStr);
}

void __fastcall Detour_CRpgInventoryItem_Unpack(uintptr_t dstItem, uintptr_t srcPacked) {
    g_origInventoryItemUnpack(dstItem, srcPacked);
    if (IsLikelyUserPtr(dstItem)) {
        RepairFishingRodGridIfNeeded(dstItem + 0x18, "Unpack");
    }
}

// ============================================================================
// Helper Verification & Hook Installation
// ============================================================================

std::string FormatHexBytes(const uint8_t* data, size_t len) {
    if (!data || len == 0) return {};
    static const char kHex[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(len * 3);
    for (size_t i = 0; i < len; ++i) {
        if (i > 0) out.push_back(' ');
        out.push_back(kHex[(data[i] >> 4) & 0xF]);
        out.push_back(kHex[data[i] & 0xF]);
    }
    return out;
}

void LogGameDllDiagnostics(HMODULE hGame, uintptr_t checkRva, const uint8_t* expected, size_t expectedLen, const char* label, size_t lastMatches) {
    if (!hGame) return;
    wchar_t pathBuf[MAX_PATH * 4]{};
    const DWORD n = GetModuleFileNameW(hGame, pathBuf, static_cast<DWORD>(sizeof(pathBuf) / sizeof(pathBuf[0])));
    uint64_t fileSize = 0;
    uint32_t peTimestamp = 0;
    std::string utf8Path = "<unknown>";
    if (n > 0 && n < sizeof(pathBuf) / sizeof(pathBuf[0])) {
        const std::wstring wpath(pathBuf, n);
        const int needed = WideCharToMultiByte(CP_UTF8, 0, wpath.data(), static_cast<int>(wpath.size()), nullptr, 0, nullptr, nullptr);
        if (needed > 0) {
            utf8Path.assign(static_cast<size_t>(needed), '\0');
            WideCharToMultiByte(CP_UTF8, 0, wpath.data(), static_cast<int>(wpath.size()), utf8Path.data(), needed, nullptr, nullptr);
        }
        WIN32_FILE_ATTRIBUTE_DATA fad{};
        if (GetFileAttributesExW(wpath.c_str(), GetFileExInfoStandard, &fad)) {
            fileSize = (static_cast<uint64_t>(fad.nFileSizeHigh) << 32) | static_cast<uint64_t>(fad.nFileSizeLow);
        }
    }
    const uintptr_t base = reinterpret_cast<uintptr_t>(hGame);
    if (symres::IsReadableRange(base, 0x1000)) {
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        if (dos->e_magic == IMAGE_DOS_SIGNATURE && dos->e_lfanew > 0 && dos->e_lfanew < 0x1000) {
            const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + static_cast<uintptr_t>(dos->e_lfanew));
            if (nt->Signature == IMAGE_NT_SIGNATURE) {
                peTimestamp = nt->FileHeader.TimeDateStamp;
                const WORD numSec = nt->FileHeader.NumberOfSections;
                const auto* sec = IMAGE_FIRST_SECTION(nt);
                LogLine("[DIAG] FC_m64d3d12.dll path=%s | size=%llu B | PE TimeDateStamp=0x%08X | sec=%s(va=0x%llX,sz=0x%llX,ch=0x%08X) | lastMatches=%zu",
                    utf8Path.c_str(), static_cast<unsigned long long>(fileSize), peTimestamp,
                    g_gameView.codeSecName[0] ? g_gameView.codeSecName : "<none>",
                    static_cast<unsigned long long>(g_gameView.codeSecVa),
                    static_cast<unsigned long long>(g_gameView.codeSize),
                    g_gameView.codeSecChar, lastMatches);
                const WORD dumpSec = (numSec < 8) ? numSec : 8;
                if (symres::IsReadableRange(reinterpret_cast<uintptr_t>(sec), static_cast<size_t>(dumpSec) * sizeof(IMAGE_SECTION_HEADER))) {
                    for (WORD i = 0; i < dumpSec; ++i) {
                        char nm[9]{};
                        std::memcpy(nm, sec[i].Name, 8);
                        LogLine("[DIAG]   [%u] name=%s va=0x%08X vsz=0x%08X rsz=0x%08X ch=0x%08X",
                            static_cast<unsigned>(i), nm,
                            sec[i].VirtualAddress, sec[i].Misc.VirtualSize,
                            sec[i].SizeOfRawData, sec[i].Characteristics);
                    }
                }
            }
        }
    }
    if (peTimestamp == 0) {
        LogLine("[DIAG] FC_m64d3d12.dll path=%s | size=%llu B | PE TimeDateStamp=0x%08X | sec=%s(va=0x%llX,sz=0x%llX,ch=0x%08X) | lastMatches=%zu",
            utf8Path.c_str(), static_cast<unsigned long long>(fileSize), peTimestamp,
            g_gameView.codeSecName[0] ? g_gameView.codeSecName : "<none>",
            static_cast<unsigned long long>(g_gameView.codeSecVa),
            static_cast<unsigned long long>(g_gameView.codeSize),
            g_gameView.codeSecChar, lastMatches);
    }

    const size_t dumpLen = (expectedLen < 16) ? expectedLen : 16;
    if (dumpLen > 0) {
        uint8_t actual[16]{};
        SIZE_T copied = 0;
        if (ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(base + checkRva), actual, dumpLen, &copied) && copied > 0) {
            LogLine("[DIAG] %s @ RVA 0x%llX | actual=[%s] | expected=[%s]",
                label,
                static_cast<unsigned long long>(checkRva),
                FormatHexBytes(actual, copied).c_str(),
                FormatHexBytes(expected, dumpLen).c_str());
        } else {
            LogLine("[DIAG] %s @ RVA 0x%llX | actual=<unreadable, err=%lu> | expected=[%s]",
                label,
                static_cast<unsigned long long>(checkRva),
                GetLastError(),
                FormatHexBytes(expected, dumpLen).c_str());
        }
    }
}

bool ExtractMovRaxRipTarget(const symres::ModuleCodeView& view, uintptr_t instrAddr, uintptr_t& outTarget) {
    outTarget = 0;
    if (!symres::InCodeRange(view, instrAddr, 7)) return false;
    const auto* b = reinterpret_cast<const uint8_t*>(instrAddr);
    if (b[0] != 0x48 || b[1] != 0x8B || b[2] != 0x05) return false;
    int32_t disp = 0;
    std::memcpy(&disp, b + 3, sizeof(int32_t));
    const uintptr_t tgt = static_cast<uintptr_t>(static_cast<intptr_t>(instrAddr + 7) + static_cast<intptr_t>(disp));
    if (!symres::InModuleRange(view, tgt, sizeof(uintptr_t))) return false;
    outTarget = tgt;
    return true;
}

bool InstallAllHooks() {
    HMODULE hGame = GetModuleHandleW(L"FC_m64d3d12.dll");
    if (!hGame) return false;
    if (!g_gameView.moduleBase && !symres::InitModuleCodeView(hGame, g_gameView)) {
        LogLine("[ERROR] Failed to initialize ModuleCodeView for FC_m64d3d12.dll");
        return false;
    }
    g_gameBase = g_gameView.moduleBase;

    size_t fastCount = 0;
    size_t scanCount = 0;
    auto resolveDirect = [&](const symres::DirectSig& sig) -> uintptr_t {
        size_t cnt = 0;
        bool fast = false;
        const uintptr_t addr = symres::ResolveDirect(g_gameView, sig, &cnt, &fast);
        if (!addr) {
            LogLine("[ERROR] Direct symbol resolve failed: %s (matches=%zu, hintRva=0x%llX)",
                sig.name, cnt, static_cast<unsigned long long>(sig.hintRva));
            return 0;
        }
        if (fast) ++fastCount; else ++scanCount;
        return addr;
    };
    auto resolveCall = [&](const symres::CallXrefSig& sig) -> uintptr_t {
        size_t cnt = 0;
        bool fast = false;
        const uintptr_t addr = symres::ResolveCallTarget(g_gameView, sig, &cnt, &fast);
        if (!addr) {
            LogLine("[ERROR] CallXref symbol resolve failed: %s (matches=%zu, callerHint=0x%llX)",
                sig.name, cnt, static_cast<unsigned long long>(sig.callerHintRva));
            return 0;
        }
        if (fast) ++fastCount; else ++scanCount;
        return addr;
    };
    auto resolveRip = [&](const symres::RipXrefSig& sig) -> uintptr_t {
        size_t cnt = 0;
        bool fast = false;
        const uintptr_t addr = symres::ResolveRipTarget(g_gameView, sig, &cnt, &fast);
        if (!addr) {
            LogLine("[ERROR] RipXref symbol resolve failed: %s (matches=%zu, refHint=0x%llX)",
                sig.name, cnt, static_cast<unsigned long long>(sig.refHintRva));
            return 0;
        }
        if (fast) ++fastCount; else ++scanCount;
        return addr;
    };

    // 1. Resolve all 15 hook target functions
    const uintptr_t addrStartSuper        = g_resolvedStartSuperAddr ? g_resolvedStartSuperAddr : resolveDirect(fc6sig::kSig_StartSuper);
    const uintptr_t addrTryStartSuper     = resolveDirect(fc6sig::kSig_TryStartSuper);
    const uintptr_t addrOnNetRepSuper     = resolveDirect(fc6sig::kSig_OnNetReplicatedSuperState);
    const uintptr_t addrBackpackUpdate    = resolveDirect(fc6sig::kSig_BP_Update);
    const uintptr_t addrCanWaitForRevive  = resolveDirect(fc6sig::kSig_CanWaitForRevive);
    const uintptr_t addrManageDeathOrDown = resolveDirect(fc6sig::kSig_ManageDeathOrDown);
    const uintptr_t addrHandleDamageStim  = resolveDirect(fc6sig::kSig_HandleDamageStim);
    const uintptr_t addrOnEnterSupremo    = resolveDirect(fc6sig::kSig_OnEnterSupremoState);
    const uintptr_t addrInDeepWater       = resolveDirect(fc6sig::kSig_IsTargetInDeepWaterOrSwimming);
    const uintptr_t addrCanTriggerSuper   = resolveDirect(fc6sig::kSig_CanTriggerSuper);
    const uintptr_t addrSetIsDead         = resolveDirect(fc6sig::kSig_SetIsDead);
    const uintptr_t addrApplyDamage       = resolveDirect(fc6sig::kSig_ApplyDamage);
    const uintptr_t addrHunterVisionDeact = resolveDirect(fc6sig::kSig_HunterVision_v13);
    const uintptr_t addrGearGridValidate  = resolveDirect(fc6sig::kSig_CRpgGearGrid_ValidateGridDesc);
    const uintptr_t addrInvItemUnpack     = resolveDirect(fc6sig::kSig_CRpgInventoryItem_Unpack);
    const uintptr_t addrGearGridInit      = resolveDirect(fc6sig::kSig_CRpgGearGrid_InitOrReconcile);
    const uintptr_t addrGearGridClearCol  = resolveDirect(fc6sig::kSig_CRpgGearGrid_ClearColumn);

    if (!addrStartSuper || !addrTryStartSuper || !addrOnNetRepSuper || !addrBackpackUpdate ||
        !addrCanWaitForRevive || !addrManageDeathOrDown || !addrHandleDamageStim || !addrOnEnterSupremo ||
        !addrInDeepWater || !addrCanTriggerSuper || !addrSetIsDead || !addrApplyDamage ||
        !addrHunterVisionDeact || !addrGearGridValidate || !addrInvItemUnpack ||
        !addrGearGridInit || !addrGearGridClearCol) {
        return false;
    }

    // 2. Resolve 9 global pointers via unique RIP xrefs + 3-way cross-check InvalidDbRef
    uintptr_t refDbStart = 0, refDbTry = 0, refDbCan = 0;
    if (!ExtractMovRaxRipTarget(g_gameView, addrStartSuper + 10, refDbStart) ||
        !ExtractMovRaxRipTarget(g_gameView, addrTryStartSuper + 6, refDbTry) ||
        !ExtractMovRaxRipTarget(g_gameView, addrCanTriggerSuper + 7, refDbCan) ||
        refDbStart != refDbTry || refDbStart != refDbCan) {
        LogLine("[ERROR] InvalidDbRef 3-way cross-check failed (Start=0x%llX, Try=0x%llX, Can=0x%llX)",
            static_cast<unsigned long long>(refDbStart),
            static_cast<unsigned long long>(refDbTry),
            static_cast<unsigned long long>(refDbCan));
        return false;
    }
    g_addr_Global_InvalidDbRef     = refDbStart;
    g_addr_Global_InvalidEntHandle = resolveRip(fc6sig::kSigRip_Global_InvalidEntHandle);
    g_addr_Global_ReviveService    = resolveRip(fc6sig::kSigRip_Global_ReviveService);
    g_addr_Global_ParticleMgr      = resolveRip(fc6sig::kSigRip_Global_ParticleMgr);
    g_addr_Global_LocalPlayerMgr   = resolveRip(fc6sig::kSigRip_Global_LocalPlayerMgr);
    g_addr_Global_PlayerService    = resolveRip(fc6sig::kSigRip_Global_PlayerService);
    g_addr_Global_Fall2            = resolveRip(fc6sig::kSigRip_Global_Fall2);
    g_addr_Global_Fire1            = resolveRip(fc6sig::kSigRip_Global_Fire1);
    g_addr_Global_Fire2            = resolveRip(fc6sig::kSigRip_Global_Fire2);
    g_addr_Global_Drown            = resolveRip(fc6sig::kSigRip_Global_Drown);

    if (!g_addr_Global_InvalidEntHandle || !g_addr_Global_ReviveService || !g_addr_Global_ParticleMgr ||
        !g_addr_Global_LocalPlayerMgr || !g_addr_Global_PlayerService ||
        !g_addr_Global_Fall2 || !g_addr_Global_Fire1 || !g_addr_Global_Fire2 || !g_addr_Global_Drown) {
        return false;
    }

    // 3. Resolve all 51 direct/call helper functions
    const uintptr_t addrStopSuper          = resolveDirect(fc6sig::kSig_StopSuper);
    const uintptr_t addrFactory            = resolveDirect(fc6sig::kSig_ISuperAbility_Factory);
    const uintptr_t addrHasBonusFlag       = resolveDirect(fc6sig::kSig_HasBonusFlag);
    const uintptr_t addrIsSuperReady       = resolveDirect(fc6sig::kSig_IsSuperReadyForSelfRevive);
    const uintptr_t addrGetBackpackWeapon  = resolveDirect(fc6sig::kSig_GetBackpackWeapon);
    const uintptr_t addrGetAbilityRadius   = resolveDirect(fc6sig::kSig_GetAbilityRadius);
    const uintptr_t addrGetInventory       = resolveCall(fc6sig::kSigCall_GetInventoryFromBackpack);
    const uintptr_t addrGetPawn            = resolveCall(fc6sig::kSigCall_GetPawn);
    const uintptr_t addrGetCounters        = resolveCall(fc6sig::kSigCall_GetCounters);
    const uintptr_t addrGetPawnVehicle     = resolveDirect(fc6sig::kSig_GetPawnVehicle);
    const uintptr_t addrIsPawnSwimming     = resolveDirect(fc6sig::kSig_IsPawnSwimming);
    const uintptr_t addrExtinguishFire     = resolveDirect(fc6sig::kSig_ExtinguishFire);
    const uintptr_t addrRequestRevive      = resolveDirect(fc6sig::kSig_RequestRevive);
    const uintptr_t addrPushTriggerFloat   = resolveDirect(fc6sig::kSig_PushTriggerFloat);
    const uintptr_t addrPushTriggerBool    = resolveDirect(fc6sig::kSig_PushTriggerBool);
    const uintptr_t addrClearTrigger       = resolveDirect(fc6sig::kSig_ClearTrigger);
    const uintptr_t addrHasTrigger         = resolveDirect(fc6sig::kSig_HasTrigger);
    const uintptr_t addrIsActionAllowed    = resolveDirect(fc6sig::kSig_IsActionAllowed);
    const uintptr_t addrIsInState          = resolveDirect(fc6sig::kSig_IsInState);
    const uintptr_t addrDbRefLookup        = resolveCall(fc6sig::kSigCall_DbRefLookup);
    const uintptr_t addrGetWpnCompFast     = resolveCall(fc6sig::kSigCall_GetWpnCompFast);
    const uintptr_t addrGetWpnCompType     = resolveCall(fc6sig::kSigCall_GetWpnCompType);
    const uintptr_t addrGetEntityCompSlow  = resolveDirect(fc6sig::kSig_GetEntityCompSlow);
    const uintptr_t addrGetMagCapacity     = resolveDirect(fc6sig::kSig_GetMagCapacity);
    const uintptr_t addrSetAmmoInClip      = resolveDirect(fc6sig::kSig_SetAmmoInClip);
    const uintptr_t addrCastArtilleryStrat = resolveCall(fc6sig::kSigCall_CastArtilleryStrat);
    const uintptr_t addrCollectTargets     = resolveDirect(fc6sig::kSig_CollectArtilleryTargets);
    const uintptr_t addrSetArtilleryTgts   = resolveDirect(fc6sig::kSig_SetArtilleryTargets);
    const uintptr_t addrFreeTargetVec      = resolveCall(fc6sig::kSigCall_FreeTargetVec);
    const uintptr_t addrGetWeaponHolder    = resolveDirect(fc6sig::kSig_GetWeaponHolder);
    const uintptr_t addrPoolUpdate         = resolveDirect(fc6sig::kSig_PoolUpdate);
    const uintptr_t addrMortarUpdate       = resolveDirect(fc6sig::kSig_Mortar_v48);
    const uintptr_t addrMortarInit         = resolveDirect(fc6sig::kSig_Mortar_v50);
    const uintptr_t addrArtilleryVfxStop   = resolveDirect(fc6sig::kSig_Artillery_VFXStop);
    const uintptr_t addrFindLocalByEntId   = resolveDirect(fc6sig::kSig_FindLocalPlayerByEntId);
    const uintptr_t addrIsPlayerLocal      = resolveDirect(fc6sig::kSig_IsPlayerLocal);
    const uintptr_t addrNetObjIsValid      = resolveCall(fc6sig::kSigCall_CNetObjectRef_IsValid);
    const uintptr_t addrIsValidItemDesc    = resolveCall(fc6sig::kSigCall_IsValidItemDescriptorRef);
    const uintptr_t addrIsLocalPlrHandle   = resolveCall(fc6sig::kSigCall_IsLocalPlayerHandle);
    const uintptr_t addrGetHvWpnItemId     = resolveDirect(fc6sig::kSig_GetHunterVisionWpnItemId);
    const uintptr_t addrGetWpnCompByItemId = resolveDirect(fc6sig::kSig_GetWpnCompByItemId);
    const uintptr_t addrAdrenalineActivate = resolveDirect(fc6sig::kSig_Adrenaline_v12);
    const uintptr_t addrEmpVfxStart        = resolveDirect(fc6sig::kSig_EMP_v9);
    const uintptr_t addrEmpActivate        = resolveDirect(fc6sig::kSig_EMP_v12);
    const uintptr_t addrEmpUpdate          = resolveDirect(fc6sig::kSig_EMP_v4);
    const uintptr_t addrFirebombActivate   = resolveDirect(fc6sig::kSig_Firebomb_v12);
    const uintptr_t addrFirebombUpdate     = resolveDirect(fc6sig::kSig_Firebomb_v4);
    const uintptr_t addrArtilleryActivate  = resolveDirect(fc6sig::kSig_Artillery_v12);
    const uintptr_t addrMedicActivate      = resolveDirect(fc6sig::kSig_Medic_v12);
    const uintptr_t addrMedicDeactivate    = resolveDirect(fc6sig::kSig_Medic_v13);
    const uintptr_t addrMedicUpdate        = resolveDirect(fc6sig::kSig_Medic_v4);

    if (!addrStopSuper || !addrFactory || !addrHasBonusFlag || !addrIsSuperReady ||
        !addrGetBackpackWeapon || !addrGetAbilityRadius || !addrGetInventory || !addrGetPawn ||
        !addrGetCounters || !addrGetPawnVehicle || !addrIsPawnSwimming || !addrExtinguishFire ||
        !addrRequestRevive || !addrPushTriggerFloat || !addrPushTriggerBool || !addrClearTrigger ||
        !addrHasTrigger || !addrIsActionAllowed || !addrIsInState || !addrDbRefLookup ||
        !addrGetWpnCompFast || !addrGetWpnCompType || !addrGetEntityCompSlow || !addrGetMagCapacity ||
        !addrSetAmmoInClip || !addrCastArtilleryStrat || !addrCollectTargets || !addrSetArtilleryTgts ||
        !addrFreeTargetVec || !addrGetWeaponHolder || !addrPoolUpdate || !addrMortarUpdate ||
        !addrMortarInit || !addrArtilleryVfxStop || !addrFindLocalByEntId || !addrIsPlayerLocal ||
        !addrNetObjIsValid || !addrIsValidItemDesc || !addrIsLocalPlrHandle || !addrGetHvWpnItemId ||
        !addrGetWpnCompByItemId || !addrAdrenalineActivate ||
        !addrEmpVfxStart || !addrEmpActivate || !addrEmpUpdate || !addrFirebombActivate ||
        !addrFirebombUpdate || !addrArtilleryActivate || !addrMedicActivate || !addrMedicDeactivate ||
        !addrMedicUpdate) {
        return false;
    }

    // Cross-check IsLocalPlayerHandle internal `48 8B 0D <disp32>` targets Global_LocalPlayerMgr
    {
        const auto* ilp = reinterpret_cast<const uint8_t*>(addrIsLocalPlrHandle);
        if (ilp[3] != 0x48 || ilp[4] != 0x8B || ilp[5] != 0x0D) {
            LogLine("[ERROR] IsLocalPlayerHandle opcode cross-check failed!");
            return false;
        }
        int32_t disp = 0;
        std::memcpy(&disp, ilp + 6, sizeof(int32_t));
        const uintptr_t mgrRef = static_cast<uintptr_t>(static_cast<intptr_t>(addrIsLocalPlrHandle + 10) + static_cast<intptr_t>(disp));
        if (mgrRef != g_addr_Global_LocalPlayerMgr) {
            LogLine("[ERROR] IsLocalPlayerHandle LocalPlayerMgr cross-check failed (0x%llX != 0x%llX)",
                static_cast<unsigned long long>(mgrRef),
                static_cast<unsigned long long>(g_addr_Global_LocalPlayerMgr));
            return false;
        }
    }

    // 4. Resolve Base_v10, Firebomb_v13, and EMP_v13 via cross-checked vtables
    const uintptr_t fbVtable = resolveRip(fc6sig::kSigRip_FirebombVtable);
    const uintptr_t empVtable = resolveRip(fc6sig::kSigRip_EmpVtable);
    if (!fbVtable || !empVtable) return false;

    const uintptr_t fbVt4  = symres::ResolveVtableSlot(g_gameView, fbVtable, 4, nullptr, nullptr, 0);
    const uintptr_t fbVt12 = symres::ResolveVtableSlot(g_gameView, fbVtable, 12, nullptr, nullptr, 0);
    const uintptr_t addrBaseVfxStop = symres::ResolveVtableSlot(
        g_gameView, fbVtable, 10, fc6sig::kTgtPat_Base_v10, fc6sig::kTgtMask_Base_v10, sizeof(fc6sig::kTgtPat_Base_v10));
    const uintptr_t addrFirebombDeactivate = symres::ResolveVtableSlot(
        g_gameView, fbVtable, 13, fc6sig::kTgtPat_Firebomb_v13, fc6sig::kTgtMask_Firebomb_v13, sizeof(fc6sig::kTgtPat_Firebomb_v13));
    if (fbVt4 != addrFirebombUpdate || fbVt12 != addrFirebombActivate || !addrBaseVfxStop || !addrFirebombDeactivate) {
        LogLine("[ERROR] Firebomb vtable cross-check failed (vt=0x%llX, v4=0x%llX/0x%llX, v12=0x%llX/0x%llX, v10=0x%llX, v13=0x%llX)",
            static_cast<unsigned long long>(fbVtable),
            static_cast<unsigned long long>(fbVt4), static_cast<unsigned long long>(addrFirebombUpdate),
            static_cast<unsigned long long>(fbVt12), static_cast<unsigned long long>(addrFirebombActivate),
            static_cast<unsigned long long>(addrBaseVfxStop),
            static_cast<unsigned long long>(addrFirebombDeactivate));
        return false;
    }

    const uintptr_t empVt4  = symres::ResolveVtableSlot(g_gameView, empVtable, 4, nullptr, nullptr, 0);
    const uintptr_t empVt10 = symres::ResolveVtableSlot(g_gameView, empVtable, 10, nullptr, nullptr, 0);
    const uintptr_t empVt12 = symres::ResolveVtableSlot(g_gameView, empVtable, 12, nullptr, nullptr, 0);
    const uintptr_t addrEmpDeactivate = symres::ResolveVtableSlot(
        g_gameView, empVtable, 13, fc6sig::kTgtPat_EMP_v13, fc6sig::kTgtMask_EMP_v13, sizeof(fc6sig::kTgtPat_EMP_v13));
    if (empVt4 != addrEmpUpdate || empVt10 != addrBaseVfxStop || empVt12 != addrEmpActivate || !addrEmpDeactivate) {
        LogLine("[ERROR] EMP vtable cross-check failed (vt=0x%llX, v4=0x%llX/0x%llX, v10=0x%llX/0x%llX, v12=0x%llX/0x%llX, v13=0x%llX)",
            static_cast<unsigned long long>(empVtable),
            static_cast<unsigned long long>(empVt4), static_cast<unsigned long long>(addrEmpUpdate),
            static_cast<unsigned long long>(empVt10), static_cast<unsigned long long>(addrBaseVfxStop),
            static_cast<unsigned long long>(empVt12), static_cast<unsigned long long>(addrEmpActivate),
            static_cast<unsigned long long>(addrEmpDeactivate));
        return false;
    }

    g_fnStopSuper               = reinterpret_cast<PFN_StopSuper>(addrStopSuper);
    g_fnFactory                 = reinterpret_cast<PFN_Factory>(addrFactory);
    g_fnHasBonusFlag            = reinterpret_cast<PFN_HasBonusFlag>(addrHasBonusFlag);
    g_fnIsSuperReady            = reinterpret_cast<PFN_IsSuperReady>(addrIsSuperReady);
    g_fnGetBackpackWeapon       = reinterpret_cast<PFN_GetBackpackWeapon>(addrGetBackpackWeapon);
    g_fnGetAbilityRadius        = reinterpret_cast<PFN_GetAbilityRadius>(addrGetAbilityRadius);
    g_fnGetInventory            = reinterpret_cast<PFN_GetInventoryFromBp>(addrGetInventory);
    g_fnGetPawn                 = reinterpret_cast<PFN_GetPawn>(addrGetPawn);
    g_fnGetCounters             = reinterpret_cast<PFN_GetCounters>(addrGetCounters);
    g_fnGetPawnVehicle          = reinterpret_cast<PFN_GetPawnVehicle>(addrGetPawnVehicle);
    g_fnIsPawnSwimming          = reinterpret_cast<PFN_IsPawnSwimming>(addrIsPawnSwimming);
    g_fnExtinguishFire          = reinterpret_cast<PFN_ExtinguishFire>(addrExtinguishFire);
    g_fnRequestRevive           = reinterpret_cast<PFN_RequestRevive>(addrRequestRevive);
    g_fnPushTriggerFloat        = reinterpret_cast<PFN_PushTriggerFloat>(addrPushTriggerFloat);
    g_fnPushTriggerBool         = reinterpret_cast<PFN_PushTriggerBool>(addrPushTriggerBool);
    g_fnClearTrigger            = reinterpret_cast<PFN_ClearTrigger>(addrClearTrigger);
    g_fnHasTrigger              = reinterpret_cast<PFN_HasTrigger>(addrHasTrigger);
    g_fnIsActionAllowed         = reinterpret_cast<PFN_IsActionAllowed>(addrIsActionAllowed);
    g_fnIsInState               = reinterpret_cast<PFN_IsInState>(addrIsInState);
    g_fnDbRefLookup             = reinterpret_cast<PFN_DbRefLookup>(addrDbRefLookup);
    g_fnGetWpnCompFast          = reinterpret_cast<PFN_GetWpnCompFast>(addrGetWpnCompFast);
    g_fnGetWpnCompType          = reinterpret_cast<PFN_GetWpnCompType>(addrGetWpnCompType);
    g_fnGetEntityCompSlow       = reinterpret_cast<PFN_GetEntityCompSlow>(addrGetEntityCompSlow);
    g_fnGetMagCapacity          = reinterpret_cast<PFN_GetMagCapacity>(addrGetMagCapacity);
    g_fnSetAmmoInClip           = reinterpret_cast<PFN_SetAmmoInClip>(addrSetAmmoInClip);
    g_fnCastArtilleryStrat      = reinterpret_cast<PFN_CastArtilleryStrat>(addrCastArtilleryStrat);
    g_fnCollectArtilleryTargets = reinterpret_cast<PFN_CollectArtilleryTargets>(addrCollectTargets);
    g_fnSetArtilleryTargets     = reinterpret_cast<PFN_SetArtilleryTargets>(addrSetArtilleryTgts);
    g_fnFreeTargetVec           = reinterpret_cast<PFN_FreeTargetVec>(addrFreeTargetVec);
    g_fnGetWeaponHolder         = reinterpret_cast<PFN_GetWeaponHolder>(addrGetWeaponHolder);
    g_fnPoolUpdate              = reinterpret_cast<PFN_PoolUpdate>(addrPoolUpdate);
    g_fnMortarUpdate            = reinterpret_cast<PFN_MortarUpdate>(addrMortarUpdate);
    g_fnMortarInit              = reinterpret_cast<PFN_MortarInit>(addrMortarInit);
    g_fnArtilleryVfxStop        = reinterpret_cast<PFN_ArtilleryVfxStop>(addrArtilleryVfxStop);
    g_fnFindLocalPlayerByEntId  = reinterpret_cast<PFN_FindLocalPlayerByEntId>(addrFindLocalByEntId);
    g_fnNetObjIsValid           = reinterpret_cast<PFN_CNetObjectRef_IsValid>(addrNetObjIsValid);
    g_fnIsValidItemDescRef       = reinterpret_cast<PFN_IsValidItemDescRef>(addrIsValidItemDesc);
    g_fnIsLocalPlayerHandle      = reinterpret_cast<PFN_IsLocalPlayerHandle>(addrIsLocalPlrHandle);
    g_fnGetHunterVisionWpnItemId = reinterpret_cast<PFN_GetHunterVisionWpnItemId>(addrGetHvWpnItemId);
    g_fnGetWpnCompByItemId       = reinterpret_cast<PFN_GetWpnCompByItemId>(addrGetWpnCompByItemId);
    g_fnGearGridInitOrReconcile  = reinterpret_cast<PFN_GearGridInit>(addrGearGridInit);
    g_fnGearGridClearColumn      = reinterpret_cast<PFN_GearGridClearColumn>(addrGearGridClearCol);
    g_isPlayerLocalVerified     = true;
    g_fnAdrenalineActivate      = reinterpret_cast<PFN_AbilityActivate>(addrAdrenalineActivate);
    g_fnBaseVfxStop             = reinterpret_cast<PFN_AbilityActivate>(addrBaseVfxStop);
    g_fnEmpVfxStart             = reinterpret_cast<PFN_AbilityActivate>(addrEmpVfxStart);
    g_fnEmpActivate             = reinterpret_cast<PFN_AbilityActivate>(addrEmpActivate);
    g_fnEmpDeactivate           = reinterpret_cast<PFN_AbilityActivate>(addrEmpDeactivate);
    g_fnEmpUpdate               = reinterpret_cast<PFN_AbilityUpdate>(addrEmpUpdate);
    g_fnFirebombActivate        = reinterpret_cast<PFN_AbilityActivate>(addrFirebombActivate);
    g_fnFirebombDeactivate      = reinterpret_cast<PFN_AbilityActivate>(addrFirebombDeactivate);
    g_fnFirebombUpdate          = reinterpret_cast<PFN_AbilityUpdate>(addrFirebombUpdate);
    g_fnArtilleryActivate       = reinterpret_cast<PFN_AbilityActivate>(addrArtilleryActivate);
    g_fnMedicActivate           = reinterpret_cast<PFN_AbilityActivate>(addrMedicActivate);
    g_fnMedicDeactivate         = reinterpret_cast<PFN_AbilityActivate>(addrMedicDeactivate);
    g_fnMedicUpdate             = reinterpret_cast<PFN_AbilityUpdate>(addrMedicUpdate);

    char err[256]{};

    if (!hook::InstallWithRipMovRax(
            g_hkStartSuper, "StartSuper", addrStartSuper, kPrologue_StartSuper,
            10, 0, g_addr_Global_InvalidDbRef,
            reinterpret_cast<void*>(&Detour_StartSuper),
            reinterpret_cast<void**>(&g_origStartSuper), err, sizeof(err))) {
        LogLine("[ERROR] Hook StartSuper failed: %s", err);
        return false;
    }

    if (!hook::InstallWithRipMovRax(
            g_hkTryStartSuper, "TryStartSuper", addrTryStartSuper, kPrologue_TryStartSuper,
            6, 3, g_addr_Global_InvalidDbRef,
            reinterpret_cast<void*>(&Detour_TryStartSuper),
            reinterpret_cast<void**>(&g_origTryStartSuper), err, sizeof(err))) {
        LogLine("[ERROR] Hook TryStartSuper failed: %s", err);
        return false;
    }

    if (!hook::Install(
            g_hkOnNetReplicatedSuperState, "OnNetReplicatedSuperState", addrOnNetRepSuper, kPrologue_OnNetReplicatedSuperState,
            sizeof(kPrologue_OnNetReplicatedSuperState),
            reinterpret_cast<void*>(&Detour_OnNetReplicatedSuperState),
            reinterpret_cast<void**>(&g_origOnNetReplicatedSuperState), err, sizeof(err))) {
        LogLine("[ERROR] Hook OnNetReplicatedSuperState failed: %s", err);
        return false;
    }

    if (!hook::Install(
            g_hkBackpackUpdate, "BackpackUpdate", addrBackpackUpdate, kPrologue_BP_Update,
            sizeof(kPrologue_BP_Update),
            reinterpret_cast<void*>(&Detour_BackpackUpdate),
            reinterpret_cast<void**>(&g_origBackpackUpdate), err, sizeof(err))) {
        LogLine("[ERROR] Hook BackpackUpdate failed: %s", err);
        return false;
    }

    if (!hook::Install(
            g_hkCanWaitForRevive, "CanWaitForRevive", addrCanWaitForRevive, kPrologue_CanWaitForRevive,
            sizeof(kPrologue_CanWaitForRevive),
            reinterpret_cast<void*>(&Detour_CanWaitForRevive),
            reinterpret_cast<void**>(&g_origCanWaitForRevive), err, sizeof(err))) {
        LogLine("[ERROR] Hook CanWaitForRevive failed: %s", err);
        return false;
    }

    if (!hook::Install(
            g_hkManageDeathOrDown, "ManageDeathOrDown", addrManageDeathOrDown, kPrologue_ManageDeathOrDown,
            sizeof(kPrologue_ManageDeathOrDown),
            reinterpret_cast<void*>(&Detour_ManageDeathOrDown),
            reinterpret_cast<void**>(&g_origManageDeathOrDown), err, sizeof(err))) {
        LogLine("[ERROR] Hook ManageDeathOrDown failed: %s", err);
        return false;
    }

    if (!hook::Install(
            g_hkHandleDamageStim, "HandleDamageStim", addrHandleDamageStim, kPrologue_HandleDamageStim,
            sizeof(kPrologue_HandleDamageStim),
            reinterpret_cast<void*>(&Detour_HandleDamageStim),
            reinterpret_cast<void**>(&g_origHandleDamageStim), err, sizeof(err))) {
        LogLine("[ERROR] Hook HandleDamageStim failed: %s", err);
        return false;
    }

    if (!hook::Install(
            g_hkOnEnterSupremoState, "OnEnterSupremoState", addrOnEnterSupremo, kPrologue_OnEnterSupremoState,
            sizeof(kPrologue_OnEnterSupremoState),
            reinterpret_cast<void*>(&Detour_OnEnterSupremoState),
            reinterpret_cast<void**>(&g_origOnEnterSupremoState), err, sizeof(err))) {
        LogLine("[ERROR] Hook OnEnterSupremoState failed: %s", err);
        return false;
    }

    if (!hook::Install(
            g_hkIsTargetInDeepWater, "IsTargetInDeepWaterOrSwimming", addrInDeepWater, kPrologue_IsTargetInDeepWaterOrSwimming,
            sizeof(kPrologue_IsTargetInDeepWaterOrSwimming),
            reinterpret_cast<void*>(&Detour_IsTargetInDeepWater),
            reinterpret_cast<void**>(&g_origIsTargetInDeepWater), err, sizeof(err))) {
        LogLine("[ERROR] Hook IsTargetInDeepWaterOrSwimming failed: %s", err);
        return false;
    }

    if (!hook::InstallWithRipMovRax(
            g_hkCanTriggerSuper, "CanTriggerSuper", addrCanTriggerSuper, kPrologue_CanTriggerSuper,
            7, 3, g_addr_Global_InvalidDbRef,
            reinterpret_cast<void*>(&Detour_CanTriggerSuper),
            reinterpret_cast<void**>(&g_origCanTriggerSuper), err, sizeof(err))) {
        LogLine("[ERROR] Hook CanTriggerSuper failed: %s", err);
        return false;
    }

    if (!hook::Install(
            g_hkSetIsDead, "SetIsDead", addrSetIsDead, kPrologue_SetIsDead,
            sizeof(kPrologue_SetIsDead),
            reinterpret_cast<void*>(&Detour_SetIsDead),
            reinterpret_cast<void**>(&g_origSetIsDead), err, sizeof(err))) {
        LogLine("[ERROR] Hook SetIsDead failed: %s", err);
        return false;
    }

    if (!hook::Install(
            g_hkApplyDamage, "ApplyDamage", addrApplyDamage, kPrologue_ApplyDamage,
            sizeof(kPrologue_ApplyDamage),
            reinterpret_cast<void*>(&Detour_ApplyDamage),
            reinterpret_cast<void**>(&g_origApplyDamage), err, sizeof(err))) {
        LogLine("[ERROR] Hook ApplyDamage failed: %s", err);
        return false;
    }

    if (!hook::Install(
            g_hkHunterVisionDeactivate, "HunterVisionDeactivate", addrHunterVisionDeact, kPrologue_HunterVision_v13,
            sizeof(kPrologue_HunterVision_v13),
            reinterpret_cast<void*>(&Detour_HunterVisionDeactivate),
            reinterpret_cast<void**>(&g_origHunterVisionDeactivate), err, sizeof(err))) {
        LogLine("[ERROR] Hook HunterVisionDeactivate failed: %s", err);
        return false;
    }

    if (!hook::Install(
            g_hkGearGridValidateDesc, "CRpgGearGrid_ValidateGridDesc", addrGearGridValidate, kPrologue_CRpgGearGrid_ValidateGridDesc,
            sizeof(kPrologue_CRpgGearGrid_ValidateGridDesc),
            reinterpret_cast<void*>(&Detour_CRpgGearGrid_ValidateGridDesc),
            reinterpret_cast<void**>(&g_origGearGridValidateDesc), err, sizeof(err))) {
        LogLine("[ERROR] Hook CRpgGearGrid_ValidateGridDesc failed: %s", err);
        return false;
    }

    if (!hook::Install(
            g_hkInventoryItemUnpack, "CRpgInventoryItem_Unpack", addrInvItemUnpack, kPrologue_CRpgInventoryItem_Unpack,
            sizeof(kPrologue_CRpgInventoryItem_Unpack),
            reinterpret_cast<void*>(&Detour_CRpgInventoryItem_Unpack),
            reinterpret_cast<void**>(&g_origInventoryItemUnpack), err, sizeof(err))) {
        LogLine("[ERROR] Hook CRpgInventoryItem_Unpack failed: %s", err);
        return false;
    }

    g_hooksInstalled = true;
    const uintptr_t actualStartRva = addrStartSuper - g_gameBase;
    const intptr_t delta = static_cast<intptr_t>(actualStartRva) - static_cast<intptr_t>(kRva_StartSuper);
    LogLine("[OK] All 15 Supremo Overhaul hooks installed cleanly (FC_m64d3d12.dll @ 0x%llX, PE_TS=0x%08X, mode=%s, fast=%zu, scan=%zu, StartSuper=0x%llX, delta=%+lld)",
        static_cast<unsigned long long>(g_gameBase),
        g_gameView.peTimestamp,
        (scanCount == 0 && g_usedExactFastPath) ? "ExactRVA-FastPath" : "DynamicAOB-CrossBuild",
        fastCount,
        scanCount,
        static_cast<unsigned long long>(actualStartRva),
        static_cast<long long>(delta));
    return true;
}

void UninstallAllHooks() {
    hook::Uninstall(g_hkInventoryItemUnpack);
    hook::Uninstall(g_hkGearGridValidateDesc);
    hook::Uninstall(g_hkHunterVisionDeactivate);
    hook::Uninstall(g_hkApplyDamage);
    hook::Uninstall(g_hkSetIsDead);
    hook::Uninstall(g_hkCanTriggerSuper);
    hook::Uninstall(g_hkIsTargetInDeepWater);
    hook::Uninstall(g_hkOnEnterSupremoState);
    hook::Uninstall(g_hkHandleDamageStim);
    hook::Uninstall(g_hkManageDeathOrDown);
    hook::Uninstall(g_hkCanWaitForRevive);
    hook::Uninstall(g_hkBackpackUpdate);
    hook::Uninstall(g_hkOnNetReplicatedSuperState);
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
    LogLine("FC6 Supremo Overhaul Native v1.2.9 (Co-op Host+Client, Steam+CrossBuild) initialized");
    RefreshRemappedSuperKey();
    LogLine("Config: HotReloadKey=0x%X, AnimGuard=%d, AutoRepairFishRod=%d, MedicCombo=%d, EarlyLaunch=%d, BurstDelay=%.2fs, TriadorEnh=%d, PreserveVarita=%d, PriorityRevive=%d, DownedInvul=%.1fs, PostReviveInvul=%.1fs",
        g_cfg.hotReloadKey,
        g_cfg.protectManualCancelDuringAnim ? 1 : 0,
        g_cfg.autoRepairFishingRodSlots ? 1 : 0,
        g_cfg.enableMedicCombo ? 1 : 0,
        g_cfg.medicEarlyLaunchOnAnimStart ? 1 : 0,
        g_cfg.medicExterminadorBurstSeconds,
        g_cfg.enableTriadorEnhancement ? 1 : 0,
        g_cfg.triadorPreserveLaVaritaAmmo ? 1 : 0,
        g_cfg.enablePriorityOverride ? 1 : 0,
        g_cfg.downedInvulSeconds,
        g_cfg.postReviveInvulSeconds);

    // Wait up to 60 seconds for FC_m64d3d12.dll AND StartSuper unpack (fast-path hintRva or cross-build AOB)
    HMODULE hGame = nullptr;
    bool ready = false;
    size_t lastMatches = 0;
    for (int i = 0; i < 1200 && !g_shuttingDown.load(); ++i) {
        hGame = GetModuleHandleW(L"FC_m64d3d12.dll");
        if (hGame) {
            if (!g_gameView.moduleBase) {
                symres::InitModuleCodeView(hGame, g_gameView);
            }
            if (g_gameView.moduleBase) {
                const uintptr_t hintAddr = g_gameView.moduleBase + kRva_StartSuper;
                if (symres::InCodeRange(g_gameView, hintAddr, fc6sig::kSig_StartSuper.len) &&
                    symres::VerifyMaskedBytes(hintAddr, fc6sig::kSig_StartSuper.pat, fc6sig::kSig_StartSuper.mask, fc6sig::kSig_StartSuper.len)) {
                    g_resolvedStartSuperAddr = hintAddr;
                    g_usedExactFastPath = true;
                    lastMatches = 1;
                    ready = true;
                    break;
                }
                if (i % 10 == 0) {
                    size_t matches = 0;
                    bool fast = false;
                    const uintptr_t found = symres::ResolveDirect(g_gameView, fc6sig::kSig_StartSuper, &matches, &fast);
                    lastMatches = matches;
                    if (found) {
                        g_resolvedStartSuperAddr = found;
                        g_usedExactFastPath = fast;
                        ready = true;
                        break;
                    }
                }
            }
        }
        Sleep(50);
    }

    if (g_shuttingDown.load()) {
        return 0;
    }

    if (!hGame) {
        LogLine("[INFO] FC_m64d3d12.dll not loaded in this process (standalone/test host) -> hooks skipped cleanly.");
        return 0;
    }

    if (!ready) {
        LogLine("[ERROR] Timed out waiting 60s for FC_m64d3d12.dll StartSuper unpack/AOB match. Aborting safely without patching.");
        LogGameDllDiagnostics(hGame, kRva_StartSuper, kPrologue_StartSuper, sizeof(kPrologue_StartSuper), "StartSuper", lastMatches);
        return 1;
    }

    const uintptr_t startRva = g_resolvedStartSuperAddr - g_gameView.moduleBase;
    const intptr_t delta = static_cast<intptr_t>(startRva) - static_cast<intptr_t>(kRva_StartSuper);
    LogLine("[INFO] Found FC_m64d3d12.dll at 0x%llX (PE_TS=0x%08X, mode=%s, sec=%s(va=0x%llX,sz=0x%llX,ch=0x%08X), StartSuper=0x%llX, delta=%+lld). Waiting 1500ms for engine/overlay settle...",
        static_cast<unsigned long long>(g_gameView.moduleBase),
        g_gameView.peTimestamp,
        g_usedExactFastPath ? "ExactRVA-FastPath" : "DynamicAOB-CrossBuild",
        g_gameView.codeSecName[0] ? g_gameView.codeSecName : "<none>",
        static_cast<unsigned long long>(g_gameView.codeSecVa),
        static_cast<unsigned long long>(g_gameView.codeSize),
        g_gameView.codeSecChar,
        static_cast<unsigned long long>(startRva),
        static_cast<long long>(delta));
    for (int i = 0; i < 30 && !g_shuttingDown.load(); ++i) {
        Sleep(50);
    }
    if (g_shuttingDown.load()) {
        return 0;
    }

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
        if (!g_initStarted.exchange(true)) {
            // Process-wide single-instance guard so legacy version.dll + dinput8.dll never double-hook
            wchar_t mutexName[96]{};
            std::swprintf(mutexName, 96, L"Local\\FC6_SupremoOverhaul_Active_%lu", GetCurrentProcessId());
            g_instanceMutex = CreateMutexW(nullptr, FALSE, mutexName);
            if (g_instanceMutex && GetLastError() == ERROR_ALREADY_EXISTS) {
                CloseHandle(g_instanceMutex);
                g_instanceMutex = nullptr;
                return TRUE;
            }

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
        }
    } else if (fdwReason == DLL_PROCESS_DETACH) {
        g_shuttingDown = true;
        if (g_hooksInstalled.load()) {
            UninstallAllHooks();
        }
    }
    return TRUE;
}

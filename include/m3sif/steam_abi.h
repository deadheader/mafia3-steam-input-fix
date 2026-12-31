// Minimal Steamworks ABI declarations used by the plugin.
//
// Nothing here is copied from the game. The layouts come from the public
// Steamworks SDK headers:
//   - ISteamController "SteamController003": SDK 1.36 / 1.37 isteamcontroller.h
//     (identical in both). This is the version string found in the game EXE.
//   - flat API (SteamAPI_ISteamController_*) and SteamInternal_*: SDK 1.48a
//     steam_api_flat.h / steam_api_internal.h, matching the steam_api64.dll
//     that ships with the game (exports SteamAPI_SteamController_v007).
#pragma once
#include <cstdint>

namespace m3::steam {

using HSteamPipe = int32_t;
using HSteamUser = int32_t;
using ControllerHandle = uint64_t;
using ActionSetHandle = uint64_t;
using ActionHandle = uint64_t;

constexpr int kMaxControllers = 16;  // STEAM_CONTROLLER_MAX_COUNT
constexpr int kMaxOrigins = 8;       // STEAM_CONTROLLER_MAX_ORIGINS

// The last origin value a SteamController003-era game can know about
// (k_EControllerActionOrigin_Count == 39 in SDK 1.36/1.37).
constexpr int32_t kV003OriginCount = 39;

constexpr char kController003[] = "SteamController003";

// Virtual method order of ISteamController in SDK 1.36/1.37.
enum V003Slot : int {
    kSlotInit = 0,
    kSlotShutdown = 1,
    kSlotRunFrame = 2,
    kSlotGetConnectedControllers = 3,
    kSlotShowBindingPanel = 4,
    kSlotGetActionSetHandle = 5,
    kSlotActivateActionSet = 6,
    kSlotGetCurrentActionSet = 7,
    kSlotGetDigitalActionHandle = 8,
    kSlotGetDigitalActionData = 9,
    kSlotGetDigitalActionOrigins = 10,
    kSlotGetAnalogActionHandle = 11,
    kSlotGetAnalogActionData = 12,
    kSlotGetAnalogActionOrigins = 13,
    kSlotStopAnalogActionMomentum = 14,
    kSlotTriggerHapticPulse = 15,
    kSlotTriggerRepeatedHapticPulse = 16,
    kV003SlotCount = 17,
};

// Windows x64 has a single calling convention; `this` is the first argument.
// Only methods with scalar arguments and scalar returns are declared (and
// hooked) - the two *ActionData getters return structs and are left alone.
using FnGetConnectedControllers = int (*)(void* self, ControllerHandle* handlesOut);
using FnGetHandleByName = uint64_t (*)(void* self, const char* name);
using FnActivateActionSet = void (*)(void* self, ControllerHandle controller, ActionSetHandle set);
using FnGetActionOrigins = int (*)(void* self, ControllerHandle controller, ActionSetHandle set,
                                   ActionHandle action, int32_t* originsOut);

// steam_api64.dll exports.
using FnGetHSteamPipe = HSteamPipe (*)();
using FnGetHSteamUser = HSteamUser (*)();
using FnFindOrCreateUserInterface = void* (*)(HSteamUser user, const char* version);
using FnControllerAccessor = void* (*)();  // SteamAPI_SteamController_v007
using FnFlatGetInputType = int (*)(void* self, ControllerHandle controller);
using FnFlatGetStringForOrigin = const char* (*)(void* self, int32_t origin);
using FnFlatTranslateOrigin = int32_t (*)(void* self, int destInputType, int32_t origin);

// ESteamInputType values used for translation probes (SDK 1.48a .. 1.58).
constexpr int kInputTypeSteamController = 1;
constexpr int kInputTypeXBox360 = 2;
constexpr int kInputTypeXBoxOne = 3;

const char* InputTypeName(int type);

}  // namespace m3::steam

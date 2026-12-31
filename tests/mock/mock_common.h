// Shared between the mock DLLs and the mock host.
#pragma once
#include <cstdint>

// Same virtual order as ISteamController "SteamController003" (SDK 1.36/1.37).
struct IMockController003 {
    virtual bool Init() = 0;
    virtual bool Shutdown() = 0;
    virtual void RunFrame() = 0;
    virtual int GetConnectedControllers(uint64_t* handlesOut) = 0;
    virtual bool ShowBindingPanel(uint64_t controller) = 0;
    virtual uint64_t GetActionSetHandle(const char* name) = 0;
    virtual void ActivateActionSet(uint64_t controller, uint64_t set) = 0;
    virtual uint64_t GetCurrentActionSet(uint64_t controller) = 0;
    virtual uint64_t GetDigitalActionHandle(const char* name) = 0;
    virtual uint16_t GetDigitalActionData(uint64_t controller, uint64_t action) = 0;  // not exercised
    virtual int GetDigitalActionOrigins(uint64_t controller, uint64_t set, uint64_t action, int32_t* out) = 0;
    virtual uint64_t GetAnalogActionHandle(const char* name) = 0;
    virtual uint64_t GetAnalogActionData(uint64_t controller, uint64_t action) = 0;  // not exercised
    virtual int GetAnalogActionOrigins(uint64_t controller, uint64_t set, uint64_t action, int32_t* out) = 0;
    virtual void StopAnalogActionMomentum(uint64_t controller, uint64_t action) = 0;
    virtual void TriggerHapticPulse(uint64_t controller, int pad, unsigned short us) = 0;
    virtual void TriggerRepeatedHapticPulse(uint64_t controller, int pad, unsigned short a,
                                            unsigned short b, unsigned short c, unsigned int flags) = 0;
};

constexpr uint64_t kMockController = 0x1122334455667788ull;
// Pretend "modern controller" origins start here (outside the 1..38 range a v003 game knows).
constexpr int32_t kMockModernBase = 300;

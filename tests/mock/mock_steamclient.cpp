// Mock "steamclient64.dll": implements a fake SteamController003 object.
#include <windows.h>

#include <cstring>

#include "mock_common.h"

namespace {

// MOCK_NATIVE=1: Steam knows the game's actions (classic Steam Controller setup).
// Otherwise: the layout has no native actions - every handle is 0 and every
// origin query returns nothing, as logged on a real Steam Deck.
bool Native() {
    static const bool native = [] {
        char buf[8] = {};
        return GetEnvironmentVariableA("MOCK_NATIVE", buf, sizeof(buf)) > 0 && buf[0] == '1';
    }();
    return native;
}

struct MockController003 final : IMockController003 {
    uint64_t currentSet = 0;
    bool Init() override { return true; }
    bool Shutdown() override { return true; }
    void RunFrame() override {}
    int GetConnectedControllers(uint64_t* out) override {
        out[0] = kMockController;
        return 1;
    }
    bool ShowBindingPanel(uint64_t) override { return false; }
    uint64_t GetActionSetHandle(const char* name) override {
        if (!Native()) return 0;
        return name[0] == 'W' ? 1 : name[0] == 'D' ? 2 : 3;
    }
    void ActivateActionSet(uint64_t, uint64_t set) override { currentSet = set; }
    uint64_t GetCurrentActionSet(uint64_t) override { return currentSet; }
    uint64_t GetDigitalActionHandle(const char* name) override { return Native() ? 10 + strlen(name) : 0; }
    uint16_t GetDigitalActionData(uint64_t, uint64_t) override { return 0; }
    int GetDigitalActionOrigins(uint64_t, uint64_t set, uint64_t action, int32_t* out) override {
        if (!Native()) return 0;
        // Odd actions answer with a "modern" origin, even ones with a classic one.
        out[0] = (action & 1) ? kMockModernBase + static_cast<int32_t>(action) : 1 + static_cast<int32_t>(action % 4);
        if (set == 2) {  // the driving set binds two inputs
            out[1] = 5;
            return 2;
        }
        return 1;
    }
    uint64_t GetAnalogActionHandle(const char* name) override { return Native() ? 100 + strlen(name) : 0; }
    uint64_t GetAnalogActionData(uint64_t, uint64_t) override { return 0; }
    int GetAnalogActionOrigins(uint64_t, uint64_t, uint64_t, int32_t* out) override {
        if (!Native()) return 0;
        out[0] = kMockModernBase + 50;
        return 1;
    }
    void StopAnalogActionMomentum(uint64_t, uint64_t) override {}
    void TriggerHapticPulse(uint64_t, int, unsigned short) override {}
    void TriggerRepeatedHapticPulse(uint64_t, int, unsigned short, unsigned short, unsigned short,
                                    unsigned int) override {}
};

MockController003 g_controller;
int g_fake007 = 7;

}  // namespace

extern "C" {
__declspec(dllexport) void* Mock_GetController003() { return &g_controller; }
__declspec(dllexport) void* Mock_GetController007() { return &g_fake007; }
__declspec(dllexport) int Mock_InputType(void*, uint64_t controller) {
    return controller == kMockController ? 14 : 0;
}
__declspec(dllexport) const char* Mock_OriginString(void*, int32_t origin) {
    if (origin >= kMockModernBase) return "Mock Deck Button";
    if (origin >= 1 && origin <= 4) return "Mock ABXY";
    return "Mock Other";
}
__declspec(dllexport) int32_t Mock_Translate(void*, int destType, int32_t origin) {
    if (origin < kMockModernBase) return origin;
    return destType == 1 ? 1 + (origin % 4) : 200 + destType;
}
}

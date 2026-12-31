// Mock "steam_api64.dll": the handful of exports the plugin looks for.
#include <windows.h>

#include <cstdint>
#include <cstring>

extern "C" {
__declspec(dllimport) void* Mock_GetController003();
__declspec(dllimport) void* Mock_GetController007();
__declspec(dllimport) int Mock_InputType(void*, uint64_t);
__declspec(dllimport) const char* Mock_OriginString(void*, int32_t);
__declspec(dllimport) int32_t Mock_Translate(void*, int, int32_t);

static int g_pipe = 0;

__declspec(dllexport) bool SteamAPI_Init() {
    g_pipe = 1;
    return true;
}
__declspec(dllexport) int32_t SteamAPI_GetHSteamPipe() { return g_pipe; }
__declspec(dllexport) int32_t SteamAPI_GetHSteamUser() { return g_pipe ? 1 : 0; }
__declspec(dllexport) void* SteamInternal_FindOrCreateUserInterface(int32_t, const char* version) {
    return strcmp(version, "SteamController003") == 0 ? Mock_GetController003() : nullptr;
}
__declspec(dllexport) void* SteamAPI_SteamController_v007() { return Mock_GetController007(); }
__declspec(dllexport) int SteamAPI_ISteamController_GetInputTypeForHandle(void* self, uint64_t h) {
    return Mock_InputType(self, h);
}
__declspec(dllexport) const char* SteamAPI_ISteamController_GetStringForActionOrigin(void* self, int32_t o) {
    return Mock_OriginString(self, o);
}
__declspec(dllexport) int32_t SteamAPI_ISteamController_TranslateActionOrigin(void* self, int t, int32_t o) {
    return Mock_Translate(self, t, o);
}
}

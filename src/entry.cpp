// Mafia III: Definitive Edition - Steam Input glyph fix (diagnostic build).
// Loaded as an .asi plugin. DllMain only starts a thread; everything else
// happens on that thread, outside the loader lock.
#include <windows.h>

#include <string>

#include "m3sif/config.h"
#include "m3sif/hooks.h"
#include "m3sif/log.h"

namespace {

HMODULE g_self = nullptr;

std::wstring SiblingPath(HMODULE mod, const wchar_t* fileName) {
    wchar_t buf[MAX_PATH * 4] = {};
    DWORD n = GetModuleFileNameW(mod, buf, static_cast<DWORD>(sizeof(buf) / sizeof(buf[0])));
    std::wstring path(buf, n);
    size_t slash = path.find_last_of(L"\\/");
    path = (slash == std::wstring::npos) ? L"" : path.substr(0, slash + 1);
    return path + fileName;
}

DWORD WINAPI Worker(LPVOID) {
    const std::wstring ini = SiblingPath(g_self, L"Mafia3SteamInputFix.ini");
    const m3::Config cfg = m3::LoadConfig(ini.c_str());
    if (!cfg.enabled) return 0;  // Enabled=0: leave no trace at all
    // Without a log file every M3_* call is a no-op; a log that cannot be created must not stop the fix.
    if (cfg.logging) m3::LogInit(SiblingPath(g_self, L"Mafia3SteamInputFix.log").c_str(), cfg.logLevel);
    m3::RunDiagnostics(g_self, cfg);
    return 0;
}

}  // namespace

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = inst;
        DisableThreadLibraryCalls(inst);
        HANDLE th = CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr);
        if (th) CloseHandle(th);
    }
    return TRUE;
}

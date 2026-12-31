#include "m3sif/config.h"

#include <windows.h>

namespace m3 {
namespace {

bool ReadBool(const wchar_t* ini, const wchar_t* section, const wchar_t* key, bool def) {
    return GetPrivateProfileIntW(section, key, def ? 1 : 0, ini) != 0;
}

LogLevel ReadLevel(const wchar_t* ini) {
    wchar_t buf[16] = {};
    GetPrivateProfileStringW(L"General", L"LogLevel", L"Info", buf, 16, ini);
    if (!lstrcmpiW(buf, L"Error")) return LogLevel::Error;
    if (!lstrcmpiW(buf, L"Warn") || !lstrcmpiW(buf, L"Warning")) return LogLevel::Warn;
    if (!lstrcmpiW(buf, L"Debug")) return LogLevel::Debug;
    return LogLevel::Info;
}

}  // namespace

Config LoadConfig(const wchar_t* ini) {
    Config c;
    c.enabled = ReadBool(ini, L"General", L"Enabled", c.enabled);
    c.logging = ReadBool(ini, L"General", L"Logging", c.logging);
    c.logLevel = ReadLevel(ini);
    c.diagnosticOnly = ReadBool(ini, L"General", L"DiagnosticOnly", c.diagnosticOnly);
    {
        wchar_t buf[16] = {};
        GetPrivateProfileStringW(L"Fix", L"HideSteamController", L"Auto", buf, 16, ini);
        if (!lstrcmpiW(buf, L"Always")) c.hideSteamController = Config::Hide::Always;
        else if (!lstrcmpiW(buf, L"Never")) c.hideSteamController = Config::Hide::Never;
    }
    {
        wchar_t buf[16] = {};
        GetPrivateProfileStringW(L"Fix", L"HideWhen", L"FirstPrompt", buf, 16, ini);
        c.hideFromStartup = !lstrcmpiW(buf, L"Startup");
    }
    c.queryNewerApi = ReadBool(ini, L"Diagnostics", L"QueryNewerApi", c.queryNewerApi);
    c.probeXInput = ReadBool(ini, L"Diagnostics", L"ProbeXInput", c.probeXInput);
    c.allowAnyHost = ReadBool(ini, L"Debug", L"AllowAnyHost", c.allowAnyHost);
    c.allowAnyModule = ReadBool(ini, L"Debug", L"AllowAnyModule", c.allowAnyModule);
    return c;
}

}  // namespace m3

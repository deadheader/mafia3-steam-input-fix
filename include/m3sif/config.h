#pragma once
#include "m3sif/log.h"

namespace m3 {

struct Config {
    bool enabled = true;
    LogLevel logLevel = LogLevel::Info;
    // v0.1 only observes. The key exists so the ini stays compatible with later versions.
    bool diagnosticOnly = true;
    // [Diagnostics]
    bool queryNewerApi = true;  // ask Steam (SteamController007 flat API) to name/translate origins
    bool probeXInput = true;    // report which XInput slots are connected
    // [Debug] - test harness only, not present in the shipped ini
    bool allowAnyHost = false;
    bool allowAnyModule = false;
};

Config LoadConfig(const wchar_t* iniPath);

}  // namespace m3

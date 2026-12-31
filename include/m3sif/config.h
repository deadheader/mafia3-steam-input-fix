#pragma once
#include "m3sif/log.h"

namespace m3 {

struct Config {
    bool enabled = true;
    // 0 (default) = no log file is written; the fix works the same either way.
    bool logging = false;
    LogLevel logLevel = LogLevel::Info;
    // 1 = observe and log only; values returned to the game are never changed.
    bool diagnosticOnly = false;
    // [Fix] HideSteamController: when the plugin reports "no Steam controller" to the game.
    enum class Hide { Auto, Always, Never };
    Hide hideSteamController = Hide::Auto;
    // [Fix] HideWhen: FirstPrompt = start hiding when the game first asks Steam for a
    // button glyph (keeps start-up, e.g. skipping the intro videos, as it was);
    // Startup = hide from the very beginning.
    bool hideFromStartup = false;
    // [Diagnostics]
    bool queryNewerApi = true;  // ask Steam (SteamController007 flat API) to name/translate origins
    bool probeXInput = true;    // report which XInput slots are connected
    // [Debug] - test harness only, not present in the shipped ini
    bool allowAnyHost = false;
    bool allowAnyModule = false;
};

Config LoadConfig(const wchar_t* iniPath);

}  // namespace m3

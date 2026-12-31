#pragma once
#include <windows.h>

#include "m3sif/config.h"

#define M3SIF_VERSION "0.2.0"

namespace m3 {

// Runs on the plugin's own thread (never under the loader lock). Waits for the
// game to initialise Steam, validates and installs the hooks, then keeps
// reporting (and re-evaluating the fix) until the process exits. Returns early if anything looks
// unexpected - in that case nothing in the process has been modified.
void RunDiagnostics(HMODULE self, const Config& cfg);

}  // namespace m3

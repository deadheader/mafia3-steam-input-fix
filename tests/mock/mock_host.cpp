// Mock game: behaves like a SteamController003 title and checks that the plugin
// never changes what Steam returns. Built as mafia3definitiveedition.exe.
//   mafia3definitiveedition.exe direct   -> loads the .asi itself
//   mafia3definitiveedition.exe loader   -> expects a winmm.dll ASI loader to do it
#include <windows.h>
#include <mmsystem.h>

#include <cstdio>
#include <cstring>

#include "mock_common.h"

struct Snapshot {
    int connected;
    uint64_t handle;
    uint64_t setWalk, setDrive, actA, actB, actC, analog;
    int nA, nB, nC, nAn, nA2;
    int32_t oA[8], oB[8], oC[8], oAn[8], oA2[8];
};

static void Take(IMockController003* c, Snapshot* s) {
    memset(s, 0, sizeof(*s));
    uint64_t handles[16] = {};
    s->connected = c->GetConnectedControllers(handles);
    s->handle = handles[0];
    s->setWalk = c->GetActionSetHandle("walking");
    s->setDrive = c->GetActionSetHandle("driving");
    s->actA = c->GetDigitalActionHandle("interact");
    s->actB = c->GetDigitalActionHandle("reload_weapon");
    s->actC = c->GetDigitalActionHandle("cover");
    s->analog = c->GetAnalogActionHandle("move");
    c->ActivateActionSet(s->handle, s->setWalk);
    s->nA = c->GetDigitalActionOrigins(s->handle, s->setWalk, s->actA, s->oA);
    s->nB = c->GetDigitalActionOrigins(s->handle, s->setWalk, s->actB, s->oB);
    s->nC = c->GetDigitalActionOrigins(s->handle, s->setWalk, s->actC, s->oC);
    s->nAn = c->GetAnalogActionOrigins(s->handle, s->setWalk, s->analog, s->oAn);
    c->ActivateActionSet(s->handle, s->setDrive);
    s->nA2 = c->GetDigitalActionOrigins(s->handle, s->setDrive, s->actA, s->oA2);
}

int main(int argc, char** argv) {
    const bool direct = argc > 1 && !strcmp(argv[1], "direct");
    // An MSVC-built game makes calls like these in its CRT startup; the ASI loader
    // waits for the first one before it loads plugins.
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    (void)GetCommandLineW();
    printf("host: mode=%s timeGetTime=%lu\n", direct ? "direct" : "loader",
           static_cast<unsigned long>(timeGetTime()));
    if (direct && !LoadLibraryA("Mafia3SteamInputFix.asi")) {
        printf("FAIL: could not load the plugin (error %lu)\n", GetLastError());
        return 2;
    }
    Sleep(300);
    HMODULE api = LoadLibraryA("steam_api64.dll");
    if (!api) {
        printf("FAIL: could not load mock steam_api64.dll\n");
        return 2;
    }
    using FnInit = bool (*)();
    using FnFind = void* (*)(int32_t, const char*);
    auto init = reinterpret_cast<FnInit>(reinterpret_cast<void*>(GetProcAddress(api, "SteamAPI_Init")));
    auto find = reinterpret_cast<FnFind>(
        reinterpret_cast<void*>(GetProcAddress(api, "SteamInternal_FindOrCreateUserInterface")));
    Sleep(300);
    init();
    auto* c = static_cast<IMockController003*>(find(1, "SteamController003"));

    Snapshot before;
    Take(c, &before);  // hooks are not installed yet (the plugin waits 0.5s after init)
    int mismatches = 0, rounds = 0;
    for (; rounds < 80; ++rounds) {  // ~4 seconds of "gameplay"
        Sleep(50);
        Snapshot now;
        Take(c, &now);
        if (memcmp(&before, &now, sizeof(now)) != 0) ++mismatches;
    }
    printf("host: %d rounds, %d mismatches\n", rounds, mismatches);
    printf(mismatches ? "FAIL: results changed while the plugin was active\n"
                      : "PASS: Steam results identical with and without hooks\n");
    fflush(stdout);
    return mismatches ? 1 : 0;
}

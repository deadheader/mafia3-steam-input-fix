// Mock game: behaves like a SteamController003 title. Built as mafia3definitiveedition.exe.
//   mafia3definitiveedition.exe <direct|loader> <same|hide>
//     direct -> loads the .asi itself; loader -> expects a winmm.dll ASI loader to do it
//     same   -> every Steam result must stay identical once the plugin is active
//     hide   -> GetConnectedControllers must change from 1 to 0, everything else identical
#include <windows.h>
#include <mmsystem.h>

#include <cstdio>
#include <cstring>

#include "mock_common.h"

struct Snapshot {
    int connected;
    uint64_t handle;
    uint64_t setWalk, setDrive, setGui, actA, actB, actC, analog;
    int nA, nB, nC, nAn, nA2;
    int32_t oA[8], oB[8], oC[8], oAn[8], oA2[8];
};

static void Take(IMockController003* c, Snapshot* s) {
    memset(s, 0, sizeof(*s));
    uint64_t handles[16] = {};
    s->connected = c->GetConnectedControllers(handles);  // the game asks this first
    s->handle = handles[0];
    s->setWalk = c->GetActionSetHandle("WalkingControls");
    s->setDrive = c->GetActionSetHandle("DrivingControls");
    s->setGui = c->GetActionSetHandle("GUIControls");
    s->actA = c->GetDigitalActionHandle("STEAM_WALK_BUTT_A");
    s->actB = c->GetDigitalActionHandle("STEAM_WALK_LEFT_SHOULDER");
    s->actC = c->GetDigitalActionHandle("STEAM_WALK_BUTT_Y");
    s->analog = c->GetAnalogActionHandle("STEAM_WALK_MOVE");
    const uint64_t pad = kMockController;  // origin queries are compared with a fixed handle
    c->ActivateActionSet(pad, s->setWalk);
    s->nA = c->GetDigitalActionOrigins(pad, s->setWalk, s->actA, s->oA);
    s->nB = c->GetDigitalActionOrigins(pad, s->setWalk, s->actB, s->oB);
    s->nC = c->GetDigitalActionOrigins(pad, s->setWalk, s->actC, s->oC);
    s->nAn = c->GetAnalogActionOrigins(pad, s->setWalk, s->analog, s->oAn);
    c->ActivateActionSet(pad, s->setDrive);
    s->nA2 = c->GetDigitalActionOrigins(pad, s->setDrive, s->actA, s->oA2);
}

int main(int argc, char** argv) {
    const bool direct = argc > 1 && !strcmp(argv[1], "direct");
    const bool expectHide = argc > 2 && !strcmp(argv[2], "hide");
    // An MSVC-built game makes calls like these in its CRT startup; the ASI loader
    // waits for the first one before it loads plugins.
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    (void)GetCommandLineW();
    printf("host: mode=%s expect=%s timeGetTime=%lu\n", direct ? "direct" : "loader",
           expectHide ? "hide" : "same", static_cast<unsigned long>(timeGetTime()));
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
    Snapshot expected = before;
    if (expectHide) {
        expected.connected = 0;
        expected.handle = 0;
    }
    int late = 0, lateBad = 0, otherBad = 0, rounds = 0;
    for (; rounds < 80; ++rounds) {  // ~4 seconds of "gameplay"
        Sleep(50);
        Snapshot now;
        Take(c, &now);
        // Everything except the connected-controller answer must never change.
        Snapshot a = now, b = before;
        a.connected = b.connected = 0;
        a.handle = b.handle = 0;
        if (memcmp(&a, &b, sizeof(a)) != 0) ++otherBad;
        if (rounds >= 40) {  // by now the plugin must be active
            ++late;
            if (now.connected != expected.connected || now.handle != expected.handle) ++lateBad;
        }
    }
    printf("host: before hooks connected=%d; %d rounds, %d late rounds, %d wrong controller answers, "
           "%d other mismatches\n", before.connected, rounds, late, lateBad, otherBad);
    const bool ok = before.connected == 1 && lateBad == 0 && otherBad == 0;
    printf(ok ? "PASS\n" : "FAIL\n");
    fflush(stdout);
    return ok ? 0 : 1;
}

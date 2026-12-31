// Hooks on Steam's ISteamController "SteamController003" implementation.
//
// Observation: what the game asks Steam about controller glyphs (action
// origins) and what Steam answers.
//
// Fix (v0.2): the game switches its button prompts to "Steam Controller" mode
// whenever Steam reports a connected controller, and then looks every glyph up
// through its native Steam actions. When the active Steam Input layout does not
// contain those actions (Steam returns handle 0 for every action set, as on a
// Steam Deck with a gamepad-style layout) the look-ups return nothing and the
// prompts are drawn empty, although input itself arrives through XInput
// emulation. In exactly that situation the plugin answers the game's
// GetConnectedControllers with 0, so the game uses its XInput path and its
// normal gamepad glyphs. Nothing else is changed.
//
// v0.3: by default the hiding only starts once the game first asks Steam for
// a glyph. Hiding from process start made the intro videos unskippable with
// the pad (tester report), so start-up is left exactly as it was.
//
// The hooks sit on the ISteamController "SteamController003" implementation
// inside Steam's own client module, not in the game executable, so they do not
// depend on game code addresses.
#include "m3sif/hooks.h"

#define PSAPI_VERSION 2
#include <psapi.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "MinHook.h"
#include "m3sif/log.h"
#include "m3sif/steam_abi.h"

namespace m3 {

namespace steam {
const char* InputTypeName(int type) {
    static const char* const kNames[] = {
        "Unknown", "SteamController", "XBox360Controller", "XBoxOneController", "GenericGamepad",
        "PS4Controller", "AppleMFiController", "AndroidController", "SwitchJoyConPair",
        "SwitchJoyConSingle", "SwitchProController", "MobileTouch", "PS3Controller",
        "PS5Controller", "SteamDeckController",
    };
    if (type >= 0 && type < static_cast<int>(sizeof(kNames) / sizeof(kNames[0]))) return kNames[type];
    return "(newer than this plugin's table)";
}
}  // namespace steam

namespace {

using namespace steam;

// Build of the game this plugin was first checked against (from the user's probe report).
constexpr DWORD kKnownExeTimestamp = 0x6ad099db;
constexpr char kExpectedExe[] = "mafia3definitiveedition.exe";

enum Kind : int { kKindSet = 0, kKindDigital = 1, kKindAnalog = 2 };
const char* const kKindName[] = {"action set", "digital action", "analog action"};

enum Counter : int {
    kCntConnected, kCntSetHandle, kCntActivate, kCntDigitalHandle, kCntDigitalOrigins,
    kCntAnalogHandle, kCntAnalogOrigins, kCntCount,
};
const char* const kCounterName[kCntCount] = {
    "GetConnectedControllers", "GetActionSetHandle", "ActivateActionSet", "GetDigitalActionHandle",
    "GetDigitalActionOrigins", "GetAnalogActionHandle", "GetAnalogActionOrigins",
};

// ---- originals (MinHook trampolines) --------------------------------------
FnGetConnectedControllers g_origConnected = nullptr;
FnGetHandleByName g_origSetHandle = nullptr;
FnActivateActionSet g_origActivate = nullptr;
FnGetHandleByName g_origDigitalHandle = nullptr;
FnGetActionOrigins g_origDigitalOrigins = nullptr;
FnGetHandleByName g_origAnalogHandle = nullptr;
FnGetActionOrigins g_origAnalogOrigins = nullptr;
// When the linker folded the digital/analog variants into one function the
// plugin cannot tell them apart and reports them as "digital|analog".
bool g_handlesFolded = false;
bool g_originsFolded = false;

// ---- observed state (guarded by g_lock) -----------------------------------
SRWLOCK g_lock = SRWLOCK_INIT;
std::atomic<unsigned long long> g_calls[kCntCount];
std::atomic<int> g_lastConnected{-1};
std::atomic<int> g_lastReported{-1};
// True while the game is told that no Steam controller is connected.
std::atomic<bool> g_hide{false};
// Set when the game first asks Steam for a glyph (an origin query).
std::atomic<bool> g_promptSeen{false};
bool g_hideFromStartup = false;
std::atomic<unsigned long long> g_hiddenCalls{0};

// Action set names the game asks Steam for (seen in the diagnostic log of the
// real game). If Steam knows none of them, the game's native Steam path is dead.
const char* const kGameActionSets[] = {"WalkingControls", "DrivingControls", "GUIControls"};

struct Guard {
    Guard() { AcquireSRWLockExclusive(&g_lock); }
    ~Guard() { ReleaseSRWLockExclusive(&g_lock); }
};

ControllerHandle g_controllers[kMaxControllers] = {};
int g_controllerCount = 0;
ActionSetHandle g_activeSet[kMaxControllers + 1] = {};
bool g_activeSetKnown[kMaxControllers + 1] = {};

std::map<std::pair<int, uint64_t>, std::string> g_names;        // (kind, handle) -> name
std::map<std::pair<int, std::string>, uint64_t> g_handleByName;  // (kind, name) -> handle

struct OriginKey {
    int kind;
    int controller;
    uint64_t set;
    uint64_t action;
    bool operator<(const OriginKey& o) const {
        if (kind != o.kind) return kind < o.kind;
        if (controller != o.controller) return controller < o.controller;
        if (set != o.set) return set < o.set;
        return action < o.action;
    }
};
struct OriginVal {
    int count;
    int32_t origins[kMaxOrigins];
    bool operator==(const OriginVal& o) const {
        return count == o.count && !memcmp(origins, o.origins, sizeof(origins));
    }
};
constexpr size_t kMaxOriginKeys = 4096;
std::map<OriginKey, OriginVal> g_origins;
std::set<int32_t> g_seenOrigins;
std::vector<int32_t> g_pendingOrigins;
unsigned long long g_droppedKeys = 0;
constexpr unsigned kMaxActivateLines = 200;
unsigned g_activateLines = 0;

// Controller handles are opaque per-session ids; the log only shows an index.
int ControllerIndexLocked(ControllerHandle h) {
    for (int i = 0; i < g_controllerCount; ++i)
        if (g_controllers[i] == h) return i;
    if (g_controllerCount < kMaxControllers) {
        g_controllers[g_controllerCount] = h;
        return g_controllerCount++;
    }
    return kMaxControllers;  // overflow bucket
}

std::string NameLocked(int kind, uint64_t handle) {
    auto it = g_names.find({kind, handle});
    return it == g_names.end() ? std::string("?") : it->second;
}

std::string CleanName(const char* name) {
    std::string out;
    if (!name) return "(null)";
    for (int i = 0; i < 80 && name[i]; ++i) {
        const char c = name[i];
        out.push_back((c >= 0x20 && c < 0x7f) ? c : '?');
    }
    return out;
}

// ---- detours ---------------------------------------------------------------
int DetourConnected(void* self, ControllerHandle* out) {
    const int n = g_origConnected(self, out);
    g_calls[kCntConnected]++;
    int reported = n;
    if (n > 0 && g_hide.load() && (g_hideFromStartup || g_promptSeen.load())) {
        if (out)
            for (int i = 0; i < n && i < kMaxControllers; ++i) out[i] = 0;
        reported = 0;
        g_hiddenCalls++;
    }
    const int prev = g_lastConnected.exchange(n);
    const int prevReported = g_lastReported.exchange(reported);
    if (prev != n || prevReported != reported)
        M3_INFO("game: GetConnectedControllers -> Steam says %d, game is told %d", n, reported);
    return reported;
}

void RememberHandle(int kind, bool folded, const char* name, uint64_t handle) {
    if (!LogEnabled(LogLevel::Info)) return;  // names are only kept for the log
    const std::string clean = CleanName(name);
    bool changed = false;
    {
        Guard g;
        auto store = [&](int k) {
            // Logged once per name (and again only if Steam hands out a different handle).
            auto it = g_handleByName.find({k, clean});
            if (it == g_handleByName.end() || it->second != handle) {
                g_handleByName[{k, clean}] = handle;
                changed = true;
            }
            g_names[{k, handle}] = clean;
        };
        store(kind);
        if (folded) store(kind == kKindDigital ? kKindAnalog : kKindDigital);
    }
    if (changed)
        M3_INFO("game: %s%s handle \"%s\" -> %llu", kKindName[kind],
                folded ? " (digital|analog)" : "", clean.c_str(),
                static_cast<unsigned long long>(handle));
}

uint64_t DetourSetHandle(void* self, const char* name) {
    const uint64_t h = g_origSetHandle(self, name);
    g_calls[kCntSetHandle]++;
    RememberHandle(kKindSet, false, name, h);
    return h;
}

uint64_t DetourDigitalHandle(void* self, const char* name) {
    const uint64_t h = g_origDigitalHandle(self, name);
    g_calls[kCntDigitalHandle]++;
    RememberHandle(kKindDigital, g_handlesFolded, name, h);
    return h;
}

uint64_t DetourAnalogHandle(void* self, const char* name) {
    const uint64_t h = g_origAnalogHandle(self, name);
    g_calls[kCntAnalogHandle]++;
    RememberHandle(kKindAnalog, false, name, h);
    return h;
}

void DetourActivate(void* self, ControllerHandle controller, ActionSetHandle set) {
    g_origActivate(self, controller, set);
    g_calls[kCntActivate]++;
    if (!LogEnabled(LogLevel::Info)) return;
    int idx;
    std::string name;
    {
        Guard g;
        idx = ControllerIndexLocked(controller);
        if (g_activeSetKnown[idx] && g_activeSet[idx] == set) return;
        g_activeSetKnown[idx] = true;
        g_activeSet[idx] = set;
        name = NameLocked(kKindSet, set);
        // A game that flips sets every frame must not flood the log.
        if (++g_activateLines > kMaxActivateLines) return;
    }
    M3_INFO("game: ActivateActionSet ctrl#%d -> set %llu (%s)", idx,
            static_cast<unsigned long long>(set), name.c_str());
}

void ObserveOrigins(int kind, bool folded, ControllerHandle controller, ActionSetHandle set,
                    ActionHandle action, int n, const int32_t* out) {
    if (!LogEnabled(LogLevel::Info)) return;  // observations are only kept for the log
    OriginVal val{};
    val.count = n;
    const int readable = (out && n > 0) ? (n < kMaxOrigins ? n : kMaxOrigins) : 0;
    for (int i = 0; i < readable; ++i) val.origins[i] = out[i];

    int idx;
    std::string setName, actionName;
    {
        Guard g;
        idx = ControllerIndexLocked(controller);
        const OriginKey key{kind, idx, set, action};
        auto it = g_origins.find(key);
        if (it != g_origins.end()) {
            if (it->second == val) return;  // unchanged: the common, silent path
            it->second = val;
        } else if (g_origins.size() < kMaxOriginKeys) {
            g_origins.emplace(key, val);
        } else {
            ++g_droppedKeys;
            return;
        }
        for (int i = 0; i < readable; ++i)
            if (g_seenOrigins.insert(val.origins[i]).second) g_pendingOrigins.push_back(val.origins[i]);
        setName = NameLocked(kKindSet, set);
        actionName = NameLocked(kind, action);
    }

    char list[160];
    int pos = 0;
    list[0] = 0;
    for (int i = 0; i < readable && pos < static_cast<int>(sizeof(list)) - 16; ++i)
        pos += snprintf(list + pos, sizeof(list) - static_cast<size_t>(pos), "%s%d", i ? ", " : "",
                        val.origins[i]);
    M3_INFO("game: %s origins ctrl#%d set=%llu(%s) action=%llu(%s) -> count=%d [%s]",
            folded ? "digital|analog" : (kind == kKindDigital ? "digital" : "analog"), idx,
            static_cast<unsigned long long>(set), setName.c_str(),
            static_cast<unsigned long long>(action), actionName.c_str(), n, list);
}

int DetourDigitalOrigins(void* self, ControllerHandle controller, ActionSetHandle set,
                         ActionHandle action, int32_t* out) {
    const int n = g_origDigitalOrigins(self, controller, set, action, out);
    g_calls[kCntDigitalOrigins]++;
    if (!g_promptSeen.exchange(true)) M3_INFO("game: first button glyph request (digital)");
    ObserveOrigins(kKindDigital, g_originsFolded, controller, set, action, n, out);
    return n;
}

int DetourAnalogOrigins(void* self, ControllerHandle controller, ActionSetHandle set,
                        ActionHandle action, int32_t* out) {
    const int n = g_origAnalogOrigins(self, controller, set, action, out);
    g_calls[kCntAnalogOrigins]++;
    if (!g_promptSeen.exchange(true)) M3_INFO("game: first button glyph request (analog)");
    ObserveOrigins(kKindAnalog, false, controller, set, action, n, out);
    return n;
}

// ---- helpers ---------------------------------------------------------------
std::string BaseNameLower(HMODULE mod) {
    wchar_t buf[MAX_PATH * 4] = {};
    const DWORD n = GetModuleFileNameW(mod, buf, static_cast<DWORD>(sizeof(buf) / sizeof(buf[0])));
    std::string out;
    DWORD start = 0;
    for (DWORD i = 0; i < n; ++i)
        if (buf[i] == L'\\' || buf[i] == L'/') start = i + 1;
    for (DWORD i = start; i < n; ++i) {
        wchar_t c = buf[i];
        if (c >= L'A' && c <= L'Z') c = static_cast<wchar_t>(c - L'A' + L'a');
        out.push_back(c < 0x80 ? static_cast<char>(c) : '?');
    }
    return out;
}

std::wstring DirOf(HMODULE mod) {
    wchar_t buf[MAX_PATH * 4] = {};
    const DWORD n = GetModuleFileNameW(mod, buf, static_cast<DWORD>(sizeof(buf) / sizeof(buf[0])));
    std::wstring path(buf, n);
    const size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? L"" : path.substr(0, slash);
}

HMODULE ModuleOf(const void* addr) {
    HMODULE mod = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       static_cast<LPCWSTR>(addr), &mod);
    return mod;
}

bool IsReadable(const void* addr, size_t size) {
    MEMORY_BASIC_INFORMATION mbi{};
    if (!addr || !VirtualQuery(addr, &mbi, sizeof(mbi))) return false;
    if (mbi.State != MEM_COMMIT || (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return false;
    const auto end = static_cast<const char*>(mbi.BaseAddress) + mbi.RegionSize;
    return static_cast<const char*>(addr) + size <= end;
}

bool IsImageCode(const void* addr) {
    MEMORY_BASIC_INFORMATION mbi{};
    if (!addr || !VirtualQuery(addr, &mbi, sizeof(mbi))) return false;
    const DWORD exec = PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    return mbi.State == MEM_COMMIT && mbi.Type == MEM_IMAGE && (mbi.Protect & exec) &&
           !(mbi.Protect & PAGE_GUARD);
}

template <typename T>
T Export(HMODULE mod, const char* name) {
    return reinterpret_cast<T>(reinterpret_cast<void*>(GetProcAddress(mod, name)));
}

void LogHost(HMODULE self, const Config& cfg, bool* hostOk) {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    M3_INFO("Mafia3SteamInputFix %s (built %s)%s", M3SIF_VERSION, __DATE__,
            cfg.diagnosticOnly ? " - DIAGNOSTIC ONLY, no values are modified" : "");
    M3_INFO("started %04d-%02d-%02d %02d:%02d:%02d", st.wYear, st.wMonth, st.wDay, st.wHour,
            st.wMinute, st.wSecond);

    const HMODULE exe = GetModuleHandleW(nullptr);
    const std::string exeName = BaseNameLower(exe);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(exe);
    DWORD stamp = 0, imageSize = 0;
    WORD machine = 0;
    if (IsReadable(dos, sizeof(*dos)) && dos->e_magic == IMAGE_DOS_SIGNATURE) {
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(
            reinterpret_cast<const char*>(exe) + dos->e_lfanew);
        if (IsReadable(nt, sizeof(*nt)) && nt->Signature == IMAGE_NT_SIGNATURE) {
            stamp = nt->FileHeader.TimeDateStamp;
            machine = nt->FileHeader.Machine;
            imageSize = nt->OptionalHeader.SizeOfImage;
        }
    }
    wchar_t exePath[MAX_PATH * 4] = {};
    GetModuleFileNameW(exe, exePath, static_cast<DWORD>(sizeof(exePath) / sizeof(exePath[0])));
    WIN32_FILE_ATTRIBUTE_DATA fad{};
    unsigned long long fileSize = 0;
    if (GetFileAttributesExW(exePath, GetFileExInfoStandard, &fad))
        fileSize = (static_cast<unsigned long long>(fad.nFileSizeHigh) << 32) | fad.nFileSizeLow;
    M3_INFO("host: %s, file size %llu, PE timestamp 0x%08lx, machine 0x%04x, image size 0x%lx",
            exeName.c_str(), fileSize, static_cast<unsigned long>(stamp), machine,
            static_cast<unsigned long>(imageSize));
    M3_INFO("host build: %s", stamp == kKnownExeTimestamp
                                  ? "matches the build this plugin was first checked on"
                                  : "DIFFERENT from the build this plugin was first checked on "
                                    "(still safe: the game executable is never patched)");

    if (const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll")) {
        using FnWineVersion = const char* (*)();
        if (auto wineVersion = Export<FnWineVersion>(ntdll, "wine_get_version"))
            M3_INFO("runtime: Wine/Proton, wine version %s", wineVersion());
        else
            M3_INFO("runtime: native Windows");
    }
    M3_INFO("plugin folder is the game folder: %s",
            DirOf(self) == DirOf(exe) ? "yes" : "no (loaded from a sub-folder)");
    static const char* const kHide[] = {"Auto", "Always", "Never"};
    g_hideFromStartup = cfg.hideFromStartup;
    M3_INFO("config: LogLevel=%d DiagnosticOnly=%d HideSteamController=%s HideWhen=%s QueryNewerApi=%d ProbeXInput=%d",
            static_cast<int>(cfg.logLevel), cfg.diagnosticOnly,
            kHide[static_cast<int>(cfg.hideSteamController)],
            cfg.hideFromStartup ? "Startup" : "FirstPrompt", cfg.queryNewerApi, cfg.probeXInput);

    *hostOk = exeName == kExpectedExe || cfg.allowAnyHost;
    if (!*hostOk)
        M3_WARN("unexpected host executable - plugin stays idle (expected %s)", kExpectedExe);
}

void LogModules(const wchar_t* gameDir) {
    HMODULE mods[1024];
    DWORD needed = 0;
    if (!K32EnumProcessModules(GetCurrentProcess(), mods, sizeof(mods), &needed)) return;
    const DWORD count = needed / sizeof(HMODULE) < 1024 ? needed / sizeof(HMODULE) : 1024;
    static const char* const kInteresting[] = {"steam", "xinput", "dinput", "gameinput", "winmm",
                                               "overlay", ".asi", "version.dll"};
    for (DWORD i = 0; i < count; ++i) {
        const std::string name = BaseNameLower(mods[i]);
        bool hit = false;
        for (const char* key : kInteresting)
            if (name.find(key) != std::string::npos) hit = true;
        if (!hit) continue;
        M3_INFO("module: %-28s %s", name.c_str(),
                DirOf(mods[i]) == gameDir ? "[game folder]" : "[elsewhere]");
    }
}

struct HookDef {
    int slot;
    const char* name;
    void* detour;
    void** original;
};

void DescribeOrigin(int32_t origin, void* c7, FnFlatGetStringForOrigin getString,
                    FnFlatTranslateOrigin translate) {
    const bool known = origin > 0 && origin < kV003OriginCount;
    if (!c7 || !getString) {
        M3_INFO("origin %d: known to a SteamController003 game: %s", origin, known ? "yes" : "NO");
        return;
    }
    auto name = [&](int32_t o) {
        const char* s = getString(c7, o);
        return CleanName(s && IsReadable(s, 1) ? s : nullptr);
    };
    char tail[400] = "";
    if (translate) {
        const int32_t sc = translate(c7, kInputTypeSteamController, origin);
        const int32_t x360 = translate(c7, kInputTypeXBox360, origin);
        const int32_t xone = translate(c7, kInputTypeXBoxOne, origin);
        snprintf(tail, sizeof(tail),
                 " | translate ->SteamController=%d \"%s\" ->XBox360=%d \"%s\" ->XBoxOne=%d \"%s\"",
                 sc, name(sc).c_str(), x360, name(x360).c_str(), xone, name(xone).c_str());
    }
    M3_INFO("origin %d: known to a SteamController003 game: %s | Steam calls it \"%s\"%s", origin,
            known ? "yes" : "NO", name(origin).c_str(), tail);
}

// Decides whether the game should be told that no Steam controller is connected.
// `lookup` is Steam's real GetActionSetHandle (never the detour).
void UpdateFix(const Config& cfg, FnGetHandleByName lookup, void* iface, bool first) {
    bool hide = false;
    const char* why = "";
    char detail[160] = "";
    if (cfg.diagnosticOnly) {
        why = "DiagnosticOnly=1";
    } else if (cfg.hideSteamController == Config::Hide::Never) {
        why = "HideSteamController=Never";
    } else if (cfg.hideSteamController == Config::Hide::Always) {
        hide = true;
        why = "HideSteamController=Always";
    } else {
        bool anyKnown = false;
        int pos = 0;
        for (const char* name : kGameActionSets) {
            const uint64_t h = lookup(iface, name);
            anyKnown |= h != 0;
            pos += snprintf(detail + pos, sizeof(detail) - static_cast<size_t>(pos), " %s=%llu", name,
                            static_cast<unsigned long long>(h));
        }
        hide = !anyKnown;
        why = anyKnown ? "Steam knows the game's action sets, native Steam path left alone"
                       : "Steam knows none of the game's action sets, native Steam path is unusable";
    }
    const bool was = g_hide.exchange(hide);
    if (first || was != hide)
        M3_INFO("fix: %s (%s;%s)",
                !hide ? "not hiding the Steam controller"
                      : g_hideFromStartup ? "HIDING the Steam controller from the game"
                                          : "will HIDE the Steam controller once the game asks for a button glyph",
                why, detail[0] ? detail : " -");
}

}  // namespace

void RunDiagnostics(HMODULE self, const Config& cfg) {
    bool hostOk = false;
    LogHost(self, cfg, &hostOk);
    if (!hostOk) return;
    const std::wstring gameDir = DirOf(GetModuleHandleW(nullptr));

    // 1. Wait until the game has loaded and initialised the Steam API.
    HMODULE steamApi = nullptr;
    FnGetHSteamPipe getPipe = nullptr;
    FnGetHSteamUser getUser = nullptr;
    FnFindOrCreateUserInterface findInterface = nullptr;
    for (unsigned tick = 0;; ++tick) {
        if (!steamApi) {
            steamApi = GetModuleHandleW(L"steam_api64.dll");
            if (steamApi) {
                getPipe = Export<FnGetHSteamPipe>(steamApi, "SteamAPI_GetHSteamPipe");
                getUser = Export<FnGetHSteamUser>(steamApi, "SteamAPI_GetHSteamUser");
                findInterface = Export<FnFindOrCreateUserInterface>(
                    steamApi, "SteamInternal_FindOrCreateUserInterface");
                M3_INFO("steam_api64.dll loaded after %.1fs %s; exports: GetHSteamPipe=%d "
                        "GetHSteamUser=%d FindOrCreateUserInterface=%d",
                        tick / 10.0, DirOf(steamApi) == gameDir ? "[game folder]" : "[elsewhere]",
                        getPipe != nullptr, getUser != nullptr, findInterface != nullptr);
                if (!getPipe || !getUser || !findInterface) {
                    M3_ERR("this steam_api64.dll lacks the exports the plugin relies on - stopping, "
                           "nothing was modified");
                    LogModules(gameDir.c_str());
                    return;
                }
            }
        }
        if (steamApi && getPipe() != 0) break;
        if (tick == 300 || tick == 1200) {
            M3_WARN("still waiting after %us: steam_api64.dll %s", tick / 10,
                    steamApi ? "is loaded but SteamAPI_Init has not completed" : "is not loaded");
            LogModules(gameDir.c_str());
        }
        Sleep(100);
    }
    Sleep(500);  // let the game finish creating its own interfaces
    LogModules(gameDir.c_str());

    // 2. Get the same interface version the game uses and validate it.
    void* iface = findInterface(getUser(), kController003);
    if (!iface || !IsReadable(iface, sizeof(void*))) {
        M3_ERR("Steam returned no usable %s interface - stopping, nothing was modified", kController003);
        return;
    }
    void** vtable = *static_cast<void***>(iface);
    if (!IsReadable(vtable, sizeof(void*) * kV003SlotCount)) {
        M3_ERR("%s vtable is not readable - stopping, nothing was modified", kController003);
        return;
    }
    const HMODULE owner = ModuleOf(vtable[kSlotGetConnectedControllers]);
    const std::string ownerName = owner ? BaseNameLower(owner) : std::string("(none)");
    M3_INFO("%s implementation lives in module %s", kController003, ownerName.c_str());
    for (int i = 0; i < kV003SlotCount; ++i) {
        if (!IsImageCode(vtable[i]) || ModuleOf(vtable[i]) != owner) {
            M3_ERR("vtable slot %d does not point at code in %s - stopping, nothing was modified", i,
                   ownerName.c_str());
            return;
        }
        M3_DBG("slot %2d -> %s+0x%llx", i, ownerName.c_str(),
               static_cast<unsigned long long>(static_cast<char*>(vtable[i]) -
                                               reinterpret_cast<char*>(owner)));
    }
    if (ownerName.find("steamclient") == std::string::npos && !cfg.allowAnyModule) {
        M3_ERR("unexpected owner module (expected Steam's client library) - stopping, nothing was modified");
        return;
    }
    ControllerHandle handles[kMaxControllers] = {};
    const int sane = static_cast<FnGetConnectedControllers>(
        reinterpret_cast<FnGetConnectedControllers>(vtable[kSlotGetConnectedControllers]))(iface, handles);
    if (sane < 0 || sane > kMaxControllers) {
        M3_ERR("sanity check failed: GetConnectedControllers returned %d - stopping, nothing was modified", sane);
        return;
    }
    M3_INFO("sanity check ok: Steam reports %d connected controller(s)", sane);

    // 3. Optional helpers from the newer flat API (read-only queries).
    void* c7 = nullptr;
    FnFlatGetInputType flatInputType = nullptr;
    FnFlatGetStringForOrigin flatString = nullptr;
    FnFlatTranslateOrigin flatTranslate = nullptr;
    if (cfg.queryNewerApi && LogEnabled(LogLevel::Info)) {  // only ever used for log lines
        if (auto accessor = Export<FnControllerAccessor>(steamApi, "SteamAPI_SteamController_v007")) {
            c7 = accessor();
            flatInputType = Export<FnFlatGetInputType>(steamApi, "SteamAPI_ISteamController_GetInputTypeForHandle");
            flatString = Export<FnFlatGetStringForOrigin>(steamApi, "SteamAPI_ISteamController_GetStringForActionOrigin");
            flatTranslate = Export<FnFlatTranslateOrigin>(steamApi, "SteamAPI_ISteamController_TranslateActionOrigin");
        }
        M3_INFO("newer API: SteamController007=%d GetInputTypeForHandle=%d GetStringForActionOrigin=%d "
                "TranslateActionOrigin=%d",
                c7 != nullptr, flatInputType != nullptr, flatString != nullptr, flatTranslate != nullptr);
    }

    // 4. Install the observation hooks.
    HookDef defs[] = {
        {kSlotGetConnectedControllers, "GetConnectedControllers", reinterpret_cast<void*>(&DetourConnected),
         reinterpret_cast<void**>(&g_origConnected)},
        {kSlotGetActionSetHandle, "GetActionSetHandle", reinterpret_cast<void*>(&DetourSetHandle),
         reinterpret_cast<void**>(&g_origSetHandle)},
        {kSlotActivateActionSet, "ActivateActionSet", reinterpret_cast<void*>(&DetourActivate),
         reinterpret_cast<void**>(&g_origActivate)},
        {kSlotGetDigitalActionHandle, "GetDigitalActionHandle", reinterpret_cast<void*>(&DetourDigitalHandle),
         reinterpret_cast<void**>(&g_origDigitalHandle)},
        {kSlotGetDigitalActionOrigins, "GetDigitalActionOrigins", reinterpret_cast<void*>(&DetourDigitalOrigins),
         reinterpret_cast<void**>(&g_origDigitalOrigins)},
        {kSlotGetAnalogActionHandle, "GetAnalogActionHandle", reinterpret_cast<void*>(&DetourAnalogHandle),
         reinterpret_cast<void**>(&g_origAnalogHandle)},
        {kSlotGetAnalogActionOrigins, "GetAnalogActionOrigins", reinterpret_cast<void*>(&DetourAnalogOrigins),
         reinterpret_cast<void**>(&g_origAnalogOrigins)},
    };
    const int defCount = static_cast<int>(sizeof(defs) / sizeof(defs[0]));
    bool skip[sizeof(defs) / sizeof(defs[0])] = {};
    for (int a = 0; a < defCount; ++a) {
        for (int b = a + 1; b < defCount; ++b) {
            if (vtable[defs[a].slot] != vtable[defs[b].slot]) continue;
            const bool handles2 = defs[a].slot == kSlotGetDigitalActionHandle && defs[b].slot == kSlotGetAnalogActionHandle;
            const bool origins2 = defs[a].slot == kSlotGetDigitalActionOrigins && defs[b].slot == kSlotGetAnalogActionOrigins;
            if (!handles2 && !origins2) {
                M3_ERR("%s and %s share one function - layout not understood, stopping, nothing was modified",
                       defs[a].name, defs[b].name);
                return;
            }
            (handles2 ? g_handlesFolded : g_originsFolded) = true;
            skip[b] = true;
            M3_WARN("%s and %s share one function; they will be reported together", defs[a].name, defs[b].name);
        }
    }
    // Decide the fix state once before the game can reach a detour.
    UpdateFix(cfg, reinterpret_cast<FnGetHandleByName>(vtable[kSlotGetActionSetHandle]), iface, true);

    MH_STATUS st = MH_Initialize();
    if (st != MH_OK) {
        M3_ERR("MH_Initialize failed: %s - stopping, nothing was modified", MH_StatusToString(st));
        return;
    }
    for (int i = 0; i < defCount; ++i) {
        if (skip[i]) continue;
        st = MH_CreateHook(vtable[defs[i].slot], defs[i].detour, defs[i].original);
        if (st != MH_OK) {
            M3_ERR("MH_CreateHook(%s) failed: %s - removing all hooks", defs[i].name, MH_StatusToString(st));
            MH_Uninitialize();
            return;
        }
    }
    st = MH_EnableHook(MH_ALL_HOOKS);
    if (st != MH_OK) {
        M3_ERR("MH_EnableHook failed: %s - removing all hooks", MH_StatusToString(st));
        MH_DisableHook(MH_ALL_HOOKS);
        MH_Uninitialize();
        return;
    }
    M3_INFO("hooks installed on %s (7 functions). Lines starting with \"game:\" are calls made "
            "by the game.", ownerName.c_str());

    // 5. Report until the process exits.
    using FnXInputCaps = DWORD(WINAPI*)(DWORD, DWORD, void*);
    std::string lastControllers, lastXInput;
    unsigned long long lastCalls[kCntCount] = {};
    bool everCalled = false;
    for (unsigned tick = 1;; ++tick) {
        Sleep(1000);

        std::vector<int32_t> pending;
        {
            Guard g;
            pending.swap(g_pendingOrigins);
        }
        for (int32_t o : pending) DescribeOrigin(o, c7, flatString, flatTranslate);

        if (tick % 2 == 0) UpdateFix(cfg, g_origSetHandle, iface, false);
        if (!LogEnabled(LogLevel::Info)) continue;  // the rest of the loop is reporting only
        if (tick % 2 == 0) {
            ControllerHandle hs[kMaxControllers] = {};
            int n = g_origConnected(iface, hs);
            if (n < 0) n = 0;
            if (n > kMaxControllers) n = kMaxControllers;
            char buf[512];
            int pos = snprintf(buf, sizeof(buf), "%d controller(s)", n);
            for (int i = 0; i < n && pos < static_cast<int>(sizeof(buf)) - 64; ++i) {
                int idx;
                {
                    Guard g;
                    idx = ControllerIndexLocked(hs[i]);
                }
                if (c7 && flatInputType) {
                    const int type = flatInputType(c7, hs[i]);
                    pos += snprintf(buf + pos, sizeof(buf) - static_cast<size_t>(pos),
                                    "; ctrl#%d type=%d %s", idx, type, InputTypeName(type));
                } else {
                    pos += snprintf(buf + pos, sizeof(buf) - static_cast<size_t>(pos), "; ctrl#%d", idx);
                }
            }
            if (lastControllers != buf) {
                lastControllers = buf;
                M3_INFO("steam input: %s", buf);
            }

            if (cfg.probeXInput) {
                const HMODULE xi = GetModuleHandleW(L"xinput9_1_0.dll");
                auto caps = xi ? Export<FnXInputCaps>(xi, "XInputGetCapabilities") : nullptr;
                char xbuf[64] = "xinput9_1_0.dll not loaded";
                if (caps) {
                    unsigned char scratch[64] = {};
                    int p = snprintf(xbuf, sizeof(xbuf), "connected slots:");
                    bool any = false;
                    for (DWORD slot = 0; slot < 4; ++slot)
                        if (caps(slot, 0, scratch) == ERROR_SUCCESS) {
                            p += snprintf(xbuf + p, sizeof(xbuf) - static_cast<size_t>(p), " %lu",
                                          static_cast<unsigned long>(slot));
                            any = true;
                        }
                    if (!any) snprintf(xbuf + p, sizeof(xbuf) - static_cast<size_t>(p), " none");
                }
                if (lastXInput != xbuf) {
                    lastXInput = xbuf;
                    M3_INFO("xinput: %s", xbuf);
                }
            }
        }

        if (tick % 30 == 0) {
            unsigned long long now[kCntCount];
            bool changed = false, any = false;
            for (int i = 0; i < kCntCount; ++i) {
                now[i] = g_calls[i].load();
                changed |= now[i] != lastCalls[i];
                any |= now[i] != 0;
            }
            if (changed) {
                char buf[512];
                int pos = 0;
                for (int i = 0; i < kCntCount; ++i)
                    pos += snprintf(buf + pos, sizeof(buf) - static_cast<size_t>(pos), "%s%s=%llu",
                                    i ? " " : "", kCounterName[i], now[i]);
                M3_INFO("calls so far: %s | controller hidden in %llu call(s)", buf, g_hiddenCalls.load());
                memcpy(lastCalls, now, sizeof(now));
            } else if (!any && !everCalled && tick == 60) {
                M3_WARN("the game has made no SteamController003 calls for 60s after hooking - "
                        "it may be using a different interface or a different copy of the API");
            }
            everCalled |= any;
            unsigned long long dropped;
            {
                Guard g;
                dropped = g_droppedKeys;
            }
            if (dropped) M3_WARN("origin table full: %llu observations not recorded", dropped);
        }
    }
}

}  // namespace m3

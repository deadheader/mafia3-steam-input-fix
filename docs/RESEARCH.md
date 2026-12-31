# Research notes

Everything below is either read from the user's own installation by
`scripts/probe_deck.py` (report dated 2026-12-31), taken from public Steamworks
SDK headers, or observed in this repository's own tests. Items marked
**hypothesis** are not established.

## Installation examined

| Item | Value |
|---|---|
| App | Mafia III: Definitive Edition, Steam app 360430, BuildID 25957813 |
| Platform | Steam Deck OLED ("Galileo"), SteamOS 3.9.10 (build 20261217.1), Proton 11.0-100 |
| Game EXE | `mafia3definitiveedition.exe`, x64 PE32+, 387 113 760 bytes |
| EXE SHA-256 | `1db8d827c1528c3b80861eeed111a3f11a357fc5683f2b5640dbe119f871abaf` |
| EXE PE timestamp | `0x6ad099db` (2026-10-15 UTC) |
| `steam_api64.dll` | 262 944 bytes, file version 05.69.73.98, PE timestamp `0x5e4f3180` (2020-02-21), SHA-256 `473f5a31…af2f1e` |
| `launcher.exe` | 32-bit .NET, separate from the game process |

The game's own version resource was not read: the first version block found in
the EXE file belongs to an embedded "Steam Client API" resource (03.27.76.74),
so the probe's `FileVersion` line for the EXE is not the game version.

## Findings

1. **The game uses the 2016 controller interface.** The EXE contains the
   interface string `SteamController003` and no `SteamInput…` string. It also
   contains exactly the 17 flat names `SteamAPI_ISteamController_*` that exist
   for that interface version, the action-set paths
   `/config/steam_controller/actionset_{walking,driving,menu}` and glyph-style
   names `steam_controller_{back,start,left_grip,right_grip}_button`.
2. **`SteamController003` only knows the 2015 Steam Controller.** In Steamworks
   SDK 1.36/1.37 `EControllerActionOrigin` ends at
   `k_EControllerActionOrigin_Count == 39`; there are no Xbox, PlayStation,
   Switch or Steam Deck origins. The interface has 17 virtual methods; the
   order used by this project is in `include/m3sif/steam_abi.h`.
3. **The shipped `steam_api64.dll` is much newer than the game code** (SDK 1.48
   era). It exports the `SteamController007` flat API including
   `TranslateActionOrigin`, `GetStringForActionOrigin` and
   `GetInputTypeForHandle`, plus `SteamInternal_FindOrCreateUserInterface`.
4. **The EXE is wrapped.** Its entry point lies in a 272 MB section that is
   readable, writable and executable (entropy 7.37), there is a `.2k` section,
   and `steam_api64.dll` is not in the static import table. Static analysis of
   game code is therefore not attempted and the EXE is never patched; the
   plugin hooks Steam's client module instead.
5. **Loader name.** The EXE statically imports `WINMM.dll` (4 functions),
   `VERSION.dll`, `DINPUT8.dll`, `XINPUT9_1_0.dll`, `WINHTTP.dll`, `dxgi.dll`,
   `d3d11.dll`, `d3d9.dll` and `bink2w64.dll`. No file named `winmm.dll`
   exists in the game folder, so the Ultimate ASI Loader can be placed there
   under that name without replacing anything.
6. `gameinputmodule.pf` (mentioned in a ProtonDB workaround) does not exist in
   this installation; `GameInputModule` is a class name inside the EXE.

## Hypotheses (to be settled by the diagnostic log)

- **H1** On a Steam Deck, Steam answers `GetDigitalActionOrigins` /
  `GetAnalogActionOrigins` with origin values of 39 or more, which the game
  has no glyph for, so it draws an empty box.
- **H2** With a "Gamepad" template layout no native action is bound, Steam
  returns zero origins, and the game still considers a Steam controller
  connected, so glyphs stay empty while XInput input works.
- **H3** `TranslateActionOrigin(k_ESteamInputType_SteamController, origin)`
  returns a usable 1..38 value for Deck origins. If so, the fix is to rewrite
  the origins the game receives; the glyphs would then be the game's own
  Steam Controller set (ABXY letters match the Deck).
- Whether the game holds Xbox-style glyphs reachable from the Steam Controller
  path is unknown.

## What the diagnostic build does

`Mafia3SteamInputFix.asi` 0.1.0-diag waits for `SteamAPI_Init`, obtains
`SteamController003` through `SteamInternal_FindOrCreateUserInterface`,
checks that all 17 vtable slots point at code in one module whose name
contains `steamclient`, sanity-calls `GetConnectedControllers`, and then
places MinHook detours on seven methods (connected controllers, the three
handle look-ups, `ActivateActionSet`, and the two origin queries). Every
detour returns the original result unchanged. Each distinct origin is also
passed to Steam's own `GetStringForActionOrigin` and `TranslateActionOrigin`
so one play session shows both the problem and what a translation would give.

## Verified so far

- Cross-compiled with MinGW-w64 (GCC 13); the `.asi` imports only
  `KERNEL32.dll` and `msvcrt.dll`.
- `scripts/test_wine.sh` under Wine 9.0 with a mock game and mock Steam DLLs:
  plugin loads directly and through Ultimate ASI Loader 10.1.4 named
  `winmm.dll` (with `WINEDLLOVERRIDES="winmm=n,b"`), hooks install, calls are
  logged with names, and results seen by the mock game are identical with and
  without the hooks.
- Without the `WINEDLLOVERRIDES` setting Wine uses its built-in `winmm` and
  the plugin is not loaded.

## Not verified

- Anything in the real game: whether the loader and plugin load next to the
  wrapped EXE under Proton 11, whether the game's calls reach the hooked
  functions, and what origins Steam returns. No in-game result exists yet.
- Native Windows, the 2026 Steam Controller, external pads.
- MSVC builds (the CMake project allows them but none was made).

## Sources

- Steamworks SDK headers 1.36, 1.37, 1.48a, 1.58 as mirrored in
  `ValveSoftware/Proton` (`lsteamclient/steamworks_sdk_*`, branch `proton_8.0`).
- MinHook v1.3.4, Ultimate ASI Loader v10.1.4 (official GitHub releases).
- The Nexus mod for Mafia: Definitive Edition was not downloaded, inspected or
  used.

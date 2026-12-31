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

## Diagnostic run in the real game (0.1.0-diag, 2026-12-31)

Steam Deck OLED, Gaming Mode, Proton 11.0-100 (Wine 11.0), launched through
MAKO's `mako-run` wrapper with `WINEDLLOVERRIDES="winmm=n,b"`. The layout in
use was not stated by the tester. Source: the tester's
`Mafia3SteamInputFix.log` and `WINMM.log`.

- The Ultimate ASI Loader loaded as `WINMM.dll` and started plugins on the
  first `GetProcAddress` call coming from the EXE's wrapper section.
- The plugin loaded, the EXE matched the probed build, and under Proton
  `SteamController003` is implemented by `lsteamclient.dll`. All seven hooks
  installed and the game's calls reach them (thousands of calls in two minutes).
- The game polls `GetConnectedControllers` and `ActivateActionSet` roughly
  every frame. Steam reported **1** connected controller.
- The game asks for three action sets - `WalkingControls`, `DrivingControls`,
  `GUIControls` - and 55 digital actions named after gamepad buttons
  (`STEAM_WALK_BUTT_A`, `STEAM_DRIVE_LEFT_SHOULDER`, `STEAM_MENU_DPAD_UP`, ...).
  **Steam returned handle 0 for every one of them.**
- Every `GetDigitalActionOrigins` / `GetAnalogActionOrigins` call (about 400)
  used set 0 / action 0 and returned **count = 0**. No origin value was ever
  returned.
- XInput slot 0 was connected throughout, i.e. Steam was emulating a gamepad.

## Conclusions

- **H1 (unknown Deck origin values) is not what happens in this setup**: Steam
  returns no origins at all, so there is nothing to translate and
  `TranslateActionOrigin` cannot help here.
- **H2 is supported by the log**: Steam reports a controller, the active layout
  has none of the game's native actions (all handles 0), origin look-ups are
  empty, while a gamepad is present through XInput emulation.
- Still an assumption: that the game falls back to its ordinary gamepad prompts
  when it is told no Steam controller is connected. This is what 0.2.0 tests.

## What 0.2.0 does

In addition to the logging above, the detour on `GetConnectedControllers`
returns 0 (and clears the handle array) while `HideSteamController` applies:

- `Auto` (default): only while Steam returns 0 for all three action set names.
  The check uses Steam's real function, is made before the hooks are enabled
  and repeated every two seconds, so a layout with working native actions is
  left untouched.
- `Always` / `Never`, and `DiagnosticOnly=1`, override this.

No other value is changed; Steam Input, the overlay and the layout stay as they
are.

## Verified so far

- Cross-compiled with MinGW-w64 (GCC 13); the `.asi` imports only
  `KERNEL32.dll` and `msvcrt.dll`.
- `scripts/test_wine.sh` under Wine 9.0 with a mock game and mock Steam DLLs,
  five scenarios: native actions known (nothing changes), all handles 0
  (controller hidden; directly and through the ASI loader), and the same with
  `DiagnosticOnly=1` and `HideSteamController=Never` (nothing changes).
- In the real game (0.1.0-diag): loader and plugin load, hooks install, calls
  are observed. The tester did not report whether the game behaved normally.

## First run of 0.2.0 in the real game (2026-12-31)

Same Deck and launch options, game started from Desktop Mode. Tester: coloured
Xbox-style A/B/X/Y prompts are now shown. Log: `fix: HIDING` from the start;
`GetConnectedControllers` answered "Steam says 1, game is told 0" on all 2338
polls in two minutes; the game made no `ActivateActionSet` or origin calls any
more, i.e. it left the Steam-controller prompt path. This supports the
remaining assumption (the game falls back to its gamepad prompts).

## Follow-up reports and 0.3

Tester, same day: in Gaming Mode everything works with 0.2, with one
regression - the intro videos can no longer be skipped with the pad, which was
possible without the mod. No log was taken for this; the cause inside the game
is not known. Since the only difference at that point is that the game is told
no Steam controller is connected, 0.3 starts hiding the controller only when
the game makes its first glyph (origin) request - in the 0.1.0 log that first
request came about 43 s after start, well after the handles were fetched at
10 s. `HideWhen=Startup` restores the 0.2 behaviour. 0.3 also ships with
logging off (`Logging=0`, loader `DebugLog=0`).

Open for 0.3 (not run in the real game yet): whether the intro can be skipped
again, and whether the game handles the Steam controller "disappearing" at the
first prompt cleanly (prompts refresh, no disconnect message).

## 0.3 result, and 0.4

Tester on 0.3 (Deck and the 2026 Steam Controller): prompts work on both. The
intro still cannot be skipped - and it cannot be skipped without the mod
either (checked by the tester with the loader disabled), so that was never
caused by the plugin. With 0.3 the game showed the keyboard prompt (Esc) at
start until the first pad input; with 0.2 it showed the pad prompt at once.
0.4 therefore removes the delayed hiding again.

Loading without a launch option: Proton's launcher script (`proton`, branch
`proton_11.0`, the lines that install DXVK) sets `d3d11`, `d3d10core`, `d3d9`
and usually `dxgi` to `n` for every game that runs on DXVK, while `winmm` is
overridden only for one unrelated app id. The game imports `d3d9.dll`
statically (2 functions, per the probe) and has no file of that name in its
folder. So 0.4 ships the same pinned loader binary as `d3d9.dll`; it forwards
to the `d3d9.dll` in system32. Mock test under Wine 9.0 with `d3d9=n` and a
native stand-in d3d9 in system32: loader and plugin load, calls are forwarded.
Not yet run on the Deck. The reference mod ships `winmm.dll` and its readme
mentions neither Linux nor launch options.

## Not verified

- 0.4 in the real game (loader as `d3d9.dll` under Proton).

- The individual prompt types (driving, combat, cover, tutorials,
  map, menus), input and rumble, restart, sleep/resume.
- Why Steam returns handle 0 (which layout is active, whether the game's
  action manifest is still registered) was not investigated.
- A layout with native actions on a newer controller (the original H1 case),
  native Windows, the 2026 Steam Controller, external pads, keyboard/mouse.
- MSVC builds.

## Reference mod (Mafia: Definitive Edition, "Steam Input Fix v1.0")

The tester supplied the archive and stated that its author agreed to it being
used as a reference. Only its README, ini and the readable strings of the
binary were looked at; nothing was executed, disassembled or copied. It
checks the SHA-256 of one specific Mafia: DE executable and hooks functions
inside that executable (glyph translator / builder, Scaleform frame calls) at
build-specific addresses, with per-prompt fallbacks. That approach does not
carry over: Mafia III is a different, wrapped executable, and the cause found
here lies before any glyph translation.

## Sources

- Steamworks SDK headers 1.36, 1.37, 1.48a, 1.58 as mirrored in
  `ValveSoftware/Proton` (`lsteamclient/steamworks_sdk_*`, branch `proton_8.0`).
- MinHook v1.3.4, Ultimate ASI Loader v10.1.4 (official GitHub releases).
- Tester-supplied logs and archive as described above.

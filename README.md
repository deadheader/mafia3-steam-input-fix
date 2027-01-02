# Mafia III: Definitive Edition - Steam Input Glyph Fix

**Download:** [Nexus Mods](https://www.nexusmods.com/mafia3definitiveedition/mods/101) ·
[GitHub releases](https://github.com/deadheader/mafia3-steam-input-fix/releases)

Fixes the missing button icons (empty black or grey boxes) in
**Mafia III: Definitive Edition** (Steam app 360430) on the Steam Deck and
other Steam Input controllers.

- No game file is modified; the mod only adds four files to the game folder.
- No launch option is needed, on Steam Deck / Proton either.
- Steam Input stays enabled and your controller layout is not changed.

**Status: 0.4.** Reported working on a Steam Deck (SteamOS 3.9, Proton 11,
Gaming Mode). Windows has not been tested. Feedback is welcome in the issues
or on the Nexus Mods page.

## Install

1. Download `Mafia3SteamInputFix-0.4.zip` from
   [Nexus Mods](https://www.nexusmods.com/mafia3definitiveedition/mods/101) or from the
   [releases page](https://github.com/deadheader/mafia3-steam-input-fix/releases).
2. Copy these four files into the game folder, next to
   `mafia3definitiveedition.exe`
   (Steam -> Mafia III -> Manage -> Browse local files):
   - `d3d9.dll`
   - `global.ini`
   - `Mafia3SteamInputFix.asi`
   - `Mafia3SteamInputFix.ini`
3. Start the game as usual.

The game has no `d3d9.dll` of its own in that folder. If one is already there
(another mod), do not overwrite it without checking what it is.

To uninstall, delete the four files. Save games are not touched.

## Troubleshooting

| Problem | What to do |
| --- | --- |
| Icons are still empty | The loader was not loaded. Rename `d3d9.dll` to `winmm.dll` and set the launch option `WINEDLLOVERRIDES="winmm=n,b" %command%`. |
| The game does not start | Delete `d3d9.dll` from the game folder; nothing from the mod is loaded then. |
| You want a log | Set `Logging=1` in `Mafia3SteamInputFix.ini` and `DebugLog=1` in `global.ini`. No logs are written by default. |
| You want the fix off without uninstalling | Set `HideSteamController=Never` in `Mafia3SteamInputFix.ini`. |

The icons you get are the game's own Xbox-style ones (coloured A/B/X/Y). The
game does not contain Steam Deck style icons.

## How it works

The game uses the old `SteamController003` Steam interface. When Steam reports
a connected controller, the game switches its prompts to a mode where it asks
Steam which button is bound to each of its own Steam actions. On the Deck,
Steam knows none of those actions (every handle is 0, every look-up returns
nothing), while the controls themselves work through gamepad (XInput)
emulation. The result is prompts with nothing to draw.

In exactly that situation the plugin answers the game's
`GetConnectedControllers` call with 0, so the game stays on its ordinary
gamepad prompts. If Steam does know the game's actions, the plugin changes
nothing. It does not patch the game executable and does not replace
`steam_api64.dll`; it hooks the functions of Steam's own interface in memory.

The plugin is loaded by [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader),
shipped as `d3d9.dll`. Proton already loads `d3d9.dll` as a native DLL for
every DXVK game, which is why no launch option is needed; the loader forwards
to the real `d3d9.dll`.

Details and evidence: [`docs/RESEARCH.md`](docs/RESEARCH.md). Test status:
[`docs/TEST_MATRIX.md`](docs/TEST_MATRIX.md).

## Build from source (Linux, cross-compile)

    sudo apt-get install g++-mingw-w64-x86-64 cmake ninja-build zip
    ./scripts/build.sh        # build/mingw/Mafia3SteamInputFix.asi
    ./scripts/package.sh      # dist/Mafia3SteamInputFix-<version>.zip
    ./scripts/test_wine.sh    # optional, needs wine64; runs a mock game

The package script downloads Ultimate ASI Loader v10.1.4 from its official
GitHub release and checks its SHA-256. No game files are part of this
repository or of the package.

## Repository layout

- `src/`, `include/` - the plugin (`Mafia3SteamInputFix.asi`)
- `config/` - the two ini files shipped in the package
- `tests/mock/` - mock game and mock Steam DLLs for testing without the game
- `scripts/` - build, package and test scripts, and `probe_deck.py`, a
  read-only probe of a local installation
- `third_party/minhook/` - MinHook v1.3.4, unmodified
- `docs/INSTALL.txt` - the readme shipped in the package

## Compatibility

Checked against one game build: BuildID 25957813, EXE timestamp `0x6ad099db`.
Because the plugin hooks Steam's interface rather than the game executable, a
game update should not break it; it refuses to hook if what it finds is not
what it expects.

## Credits and licences

- This mod: MIT, see [`LICENSE`](LICENSE).
- [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader) by ThirteenAG, MIT.
- [MinHook](https://github.com/TsudaKageyu/minhook) by Tsuda Kageyu, BSD 2-Clause.
- The idea of fixing Steam Input prompts with an ASI plugin follows
  KidProtege's Steam Input Fix for Mafia: Definitive Edition. No code or
  assets from that mod are used.

Not affiliated with 2K, Hangar 13 or Valve.

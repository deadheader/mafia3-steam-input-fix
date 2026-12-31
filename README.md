# Mafia III: Definitive Edition - Steam Input glyph fix

Goal: show correct button icons in Mafia III: Definitive Edition (Steam app
360430) on Steam Deck and newer Steam Input controllers, where the game draws
empty boxes instead.

**Status: 0.4 - the fix is reported working on a Steam Deck and a Steam Controller (0.2/0.3); 0.4 loads on the Deck without a launch option. A longer play test is pending.**
A diagnostic run on a Steam Deck showed that Steam reports a connected
controller but knows none of the game's native Steam actions, so every glyph
look-up comes back empty. In that situation the plugin tells the game that no
Steam controller is connected, so it uses its ordinary gamepad prompts. See
`docs/RESEARCH.md` for the evidence and `docs/TEST_MATRIX.md` for test status.

## Layout

- `src/`, `include/` - the plugin (`Mafia3SteamInputFix.asi`)
- `tests/mock/` - mock game and mock Steam DLLs for testing without the game
- `scripts/probe_deck.py` - read-only probe of a local installation
- `scripts/build.sh`, `scripts/package.sh`, `scripts/test_wine.sh`
- `third_party/minhook/` - MinHook v1.3.4 (BSD 2-Clause), unmodified
- `docs/INSTALL_PL.txt` - install / test / uninstall steps shipped in the ZIP

## Build (Linux, cross-compile)

    sudo apt-get install g++-mingw-w64-x86-64 cmake ninja-build zip
    ./scripts/build.sh        # build/mingw/Mafia3SteamInputFix.asi
    ./scripts/package.sh      # dist/Mafia3SteamInputFix-<version>.zip
    ./scripts/test_wine.sh    # optional, needs wine64

The package script downloads Ultimate ASI Loader v10.1.4 from its official
GitHub release and checks its SHA-256. No game files are part of this
repository or of the package.

## Compatibility

Checked against one build only: BuildID 25957813, EXE timestamp `0x6ad099db`.
The plugin does not patch the game executable; it hooks Steam's
`SteamController003` implementation and refuses to hook if the layout it finds
is not what it expects.

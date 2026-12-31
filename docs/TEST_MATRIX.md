# Test matrix

Status values: PASS / FAIL / NOT TESTED. A row is only marked from a result the
tester reported for that exact setup.

| Environment | Pad | Layout | Without mod | With 0.1.0-diag | With fix |
|---|---|---|---|---|---|
| SteamOS 3.9.10 Gaming Mode, Proton 11.0-100, via MAKO | Deck OLED built-in | not stated by tester | NOT TESTED | plugin loaded and logged (from log); in-game behaviour not reported | see note 1 |
| SteamOS Gaming Mode | Deck OLED built-in | Gamepad with Joystick Trackpad | NOT TESTED | NOT TESTED | NOT TESTED |
| Windows Steam | Steam Controller 2026 | Official | NOT TESTED | NOT TESTED | NOT TESTED |
| Windows Steam | Steam Controller 2026 | Standard Gamepad | NOT TESTED | NOT TESTED | NOT TESTED |
| Windows Steam | Xbox / XInput pad | Default | NOT TESTED | NOT TESTED | NOT TESTED |
| SteamOS + external pad | Steam Controller 2026 | Gamepad | NOT TESTED | NOT TESTED | NOT TESTED |
| Windows / Deck | Keyboard and mouse | Native | NOT TESTED | NOT TESTED | NOT TESTED |

Automated (no game): `scripts/test_wine.sh` - PASS on Wine 9.0 (mock game, five scenarios).

Note 1 (tester report + log, 2026-12-31, 0.2.0, same Deck, game started from Desktop Mode): coloured
Xbox-style A/B/X/Y prompts are visible where boxes were empty before. Log: fix active from start, the game was
told 0 controllers in all 2338 polls over two minutes and stopped calling ActivateActionSet and the origin
queries. Not yet reported: Gaming Mode, which prompts were checked, input/rumble, menus and map, restart,
sleep/resume. Not marked PASS until those are reported.

Note 2 (tester report, 2026-12-31, 0.2, Gaming Mode): "everything works", except that the intro videos cannot be
skipped any more. 0.3 changes when the hiding starts to address this; 0.3 itself: NOT TESTED in the game.

Note 3 (tester report, 2026-12-31, 0.3): Deck and Steam Controller (2026) "work normally", prompts visible; Esc
prompt shown at start until first pad input (regression vs 0.2, removed in 0.4); intro not skippable with or
without the mod. 0.4 (loader as d3d9.dll, no launch option): NOT TESTED in the game.

Note 4 (tester report, 2026-12-31, 0.4, Steam Deck): works with no launch option (loader as d3d9.dll).
Longer play test still pending; not marked PASS yet.

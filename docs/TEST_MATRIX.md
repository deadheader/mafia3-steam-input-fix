# Test matrix

Status values: PASS / FAIL / NOT TESTED. A row is only marked from a result the
tester reported for that exact setup.

| Environment | Pad | Layout | Without mod | With 0.1.0-diag (loads, game normal) | With fix |
|---|---|---|---|---|---|
| SteamOS 3.9.10 Gaming Mode, Proton 11.0-100 | Deck OLED built-in | Official | NOT TESTED | NOT TESTED | n/a (no fix yet) |
| SteamOS Gaming Mode | Deck OLED built-in | Gamepad with Joystick Trackpad | NOT TESTED | NOT TESTED | n/a |
| Windows Steam | Steam Controller 2026 | Official | NOT TESTED | NOT TESTED | n/a |
| Windows Steam | Steam Controller 2026 | Standard Gamepad | NOT TESTED | NOT TESTED | n/a |
| Windows Steam | Xbox / XInput pad | Default | NOT TESTED | NOT TESTED | n/a |
| SteamOS + external pad | Steam Controller 2026 | Gamepad | NOT TESTED | NOT TESTED | n/a |
| Windows / Deck | Keyboard and mouse | Native | NOT TESTED | NOT TESTED | n/a |

Automated (no game): `scripts/test_wine.sh` - PASS on Wine 9.0 (mock game, direct and loader modes).

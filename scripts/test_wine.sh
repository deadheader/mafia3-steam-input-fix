#!/usr/bin/env bash
# Runs the mock game with the plugin under Wine, once loading the .asi directly
# and once through the Ultimate ASI Loader (winmm.dll). Needs wine64 and a prior
# ./scripts/build.sh and ./scripts/package.sh (for the loader DLL).
set -euo pipefail
cd "$(dirname "$0")/.."
WINE="${WINE:-$(command -v wine64 || echo /usr/lib/wine/wine64)}"
export WINEDEBUG=-all WINEPREFIX="${WINEPREFIX:-$PWD/build/wineprefix}"
[ -d "${XDG_RUNTIME_DIR:-/run/user/$(id -u)}" ] || { mkdir -p "/run/user/$(id -u)" && chmod 700 "/run/user/$(id -u)"; }
fail=0
for mode in direct loader; do
  dir="build/wine-test/$mode"; rm -rf "$dir"; mkdir -p "$dir"
  cp build/mingw/Mafia3SteamInputFix.asi build/mingw/tests/mock/*.dll \
     build/mingw/tests/mock/mafia3definitiveedition.exe config/Mafia3SteamInputFix.ini "$dir/"
  if [ "$mode" = loader ]; then
    cp build/deps/ual/dinput8.dll "$dir/winmm.dll"; cp config/global.ini "$dir/"
    export WINEDLLOVERRIDES="winmm=n,b"
  fi
  out=$(cd "$dir" && timeout 120 "$WINE" mafia3definitiveedition.exe "$mode" 2>&1 | tr -d '\r') || true
  log="$dir/Mafia3SteamInputFix.log"
  check() { if grep -q "$1" "$2" 2>/dev/null; then echo "  ok   [$mode] $3"; else echo "  FAIL [$mode] $3"; fail=1; fi; }
  grep -q '^PASS' <<<"$out" && echo "  ok   [$mode] Steam results unchanged by the hooks" || { echo "  FAIL [$mode] host: $out"; fail=1; }
  check 'observation hooks installed' "$log" 'hooks installed'
  check 'digital origins ctrl#0 set=1(walking) action=23(reload_weapon) -> count=1 \[323\]' "$log" 'origins observed with names'
  check 'origin 323: known to a SteamController003 game: NO' "$log" 'unknown origin flagged and translated'
  check 'type=14 SteamDeckController' "$log" 'controller type reported'
  [ "$(grep -c 'ActivateActionSet' "$log")" -le 200 ] && echo "  ok   [$mode] set-change lines are capped" || { echo "  FAIL [$mode] log flood"; fail=1; }
done
exit $fail

#!/usr/bin/env bash
# Runs the mock game with the plugin under Wine. Needs wine64 and a prior
# ./scripts/build.sh and ./scripts/package.sh (for the loader DLL).
#
#   scenario  loading  Steam knows the actions  ini               expectation
#   native    direct   yes                      default           nothing changes
#   deck      direct   no (all handles 0)       default           controller hidden
#   deckldr   loader   no                       default           controller hidden
#   deckdiag  direct   no                       DiagnosticOnly=1  nothing changes
#   decknever direct   no                       Hide=Never        nothing changes
set -uo pipefail
cd "$(dirname "$0")/.."
WINE="${WINE:-$(command -v wine64 || echo /usr/lib/wine/wine64)}"
export WINEDEBUG=-all WINEPREFIX="${WINEPREFIX:-$PWD/build/wineprefix}"
[ -d "${XDG_RUNTIME_DIR:-/run/user/$(id -u)}" ] || { mkdir -p "/run/user/$(id -u)" && chmod 700 "/run/user/$(id -u)"; }
fail=0
ok()  { echo "  ok   [$1] $2"; }
bad() { echo "  FAIL [$1] $2"; fail=1; }
has() { if grep -q -- "$2" "$1" 2>/dev/null; then ok "$3" "$4"; else bad "$3" "$4"; fi; }
hasnt() { if grep -q -- "$2" "$1" 2>/dev/null; then bad "$3" "$4"; else ok "$3" "$4"; fi; }

run() {  # name mode native expect ini-edit
  local name=$1 mode=$2 native=$3 expect=$4 edit=$5 dir="build/wine-test/$1"
  rm -rf "$dir"; mkdir -p "$dir"
  cp build/mingw/Mafia3SteamInputFix.asi build/mingw/tests/mock/*.dll \
     build/mingw/tests/mock/mafia3definitiveedition.exe config/Mafia3SteamInputFix.ini "$dir/"
  [ -n "$edit" ] && sed -i "$edit" "$dir/Mafia3SteamInputFix.ini"
  local overrides=""
  if [ "$mode" = loader ]; then
    cp build/deps/ual/dinput8.dll "$dir/winmm.dll"; cp config/global.ini "$dir/"; overrides="winmm=n,b"
  fi
  local out
  out=$(cd "$dir" && MOCK_NATIVE=$native WINEDLLOVERRIDES="$overrides" timeout 120 "$WINE" \
        mafia3definitiveedition.exe "$mode" "$expect" 2>&1 | tr -d '\r')
  if grep -q '^PASS' <<<"$out"; then ok "$name" "mock game: $(grep '^host: before' <<<"$out")"
  else bad "$name" "mock game: $out"; fi
  LOG="$dir/Mafia3SteamInputFix.log"
  has "$LOG" 'hooks installed on steamclient64.dll' "$name" 'hooks installed'
}

run native direct 1 same ''
has   "$LOG" 'fix: not hiding the Steam controller (Steam knows' native 'fix stays off when Steam knows the action sets'
has   "$LOG" 'digital origins ctrl#0 set=1(WalkingControls) action=27(STEAM_WALK_BUTT_.) -> count=1 \[327\]' native 'origins logged with names'
has   "$LOG" 'origin 327: known to a SteamController003 game: NO' native 'unknown origin flagged and translated'
hasnt "$LOG" 'game is told 0' native 'controller never hidden'

run deck direct 0 hide ''
has "$LOG" 'fix: HIDING the Steam controller from the game (Steam knows none' deck 'fix turns on when every action set handle is 0'
has "$LOG" 'Steam says 1, game is told 0' deck 'game is told 0 controllers'
has "$LOG" 'steam input: 1 controller(s); ctrl#0 type=14 SteamDeckController' deck 'plugin itself still sees the real controller'

run deckldr loader 0 hide ''
has "$LOG" 'Steam says 1, game is told 0' deckldr 'game is told 0 controllers (via ASI loader)'

run deckdiag direct 0 same 's/^DiagnosticOnly=0/DiagnosticOnly=1/'
has   "$LOG" 'fix: not hiding the Steam controller (DiagnosticOnly=1' deckdiag 'DiagnosticOnly=1 disables the fix'
hasnt "$LOG" 'game is told 0' deckdiag 'controller never hidden'

run decknever direct 0 same 's/^HideSteamController=Auto/HideSteamController=Never/'
has   "$LOG" 'fix: not hiding the Steam controller (HideSteamController=Never' decknever 'HideSteamController=Never disables the fix'
hasnt "$LOG" 'game is told 0' decknever 'controller never hidden'

exit $fail

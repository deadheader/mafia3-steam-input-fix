#!/usr/bin/env bash
# Builds dist/Mafia3SteamInputFix-<version>.zip: plugin + ini + pinned ASI loader + licenses.
set -euo pipefail
cd "$(dirname "$0")/.."
VERSION=$(sed -n 's/^#define M3SIF_VERSION "\(.*\)"/\1/p' include/m3sif/hooks.h)
UAL_TAG=v10.1.4
UAL_URL="https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases/download/$UAL_TAG/Ultimate-ASI-Loader_x64.zip"
UAL_ZIP_SHA256=67f8e8e775b8144301e69c38139ac231bf496a4dcc766c12e48d864eda8608d3
UAL_DLL_SHA256=c4248c3cf49f2647d15a32d546cd30bfb5f572e5c95c80e62b0389baf8920d68

[ -f build/mingw/Mafia3SteamInputFix.asi ] || ./scripts/build.sh
mkdir -p build/deps/ual
if [ ! -f build/deps/ual.zip ]; then curl -fsSL -o build/deps/ual.zip "$UAL_URL"; fi
echo "$UAL_ZIP_SHA256  build/deps/ual.zip" | sha256sum -c -
python3 -c "import zipfile; zipfile.ZipFile('build/deps/ual.zip').extract('dinput8.dll', 'build/deps/ual')"
echo "$UAL_DLL_SHA256  build/deps/ual/dinput8.dll" | sha256sum -c -
[ -f build/deps/ual-license.txt ] || curl -fsSL -o build/deps/ual-license.txt \
  "https://raw.githubusercontent.com/ThirteenAG/Ultimate-ASI-Loader/$UAL_TAG/license"

stage="build/stage/Mafia3SteamInputFix"; rm -rf build/stage; mkdir -p "$stage/licenses" dist
cp build/mingw/Mafia3SteamInputFix.asi config/Mafia3SteamInputFix.ini config/global.ini "$stage/"
# The loader works under any of its supported names. d3d9.dll is used because Proton already
# runs every DXVK game with d3d9 set to "native", so the copy in the game folder is loaded
# without a launch option; on Windows the game folder is searched first anyway.
cp build/deps/ual/dinput8.dll "$stage/d3d9.dll"
cp docs/INSTALL_PL.txt "$stage/CZYTAJ.txt"
cp LICENSE "$stage/licenses/Mafia3SteamInputFix-LICENSE.txt"
cp third_party/minhook/LICENSE.txt "$stage/licenses/MinHook-LICENSE.txt"
cp build/deps/ual-license.txt "$stage/licenses/Ultimate-ASI-Loader-LICENSE.txt"
out="dist/Mafia3SteamInputFix-$VERSION.zip"; rm -f "$out"
(cd "$stage" && zip -q -r -X "../../../$out" .)
echo "package: $out"; unzip -l "$out"; sha256sum "$out"

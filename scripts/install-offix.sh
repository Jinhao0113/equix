#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
DIST_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
OFFIX_DATA="${OFFICE_DATA_DIR:-$HOME/.local/share/office-for-linux}"
PREFIX="$OFFIX_DATA/profile/prefix"
WINE_BIN="$OFFIX_DATA/wine/bin/wine"

while [[ $# -gt 0 ]]; do
  case "$1" in
    --prefix) PREFIX="$2"; shift 2 ;;
    --wine)   WINE_BIN="$2"; shift 2 ;;
    *) echo "Usage: $0 [--prefix <wineprefix>] [--wine <wine-bin>]" >&2; exit 2 ;;
  esac
done

if [[ ! -x "$WINE_BIN" ]]; then
  echo "Error: Wine binary not found at $WINE_BIN (pass --wine <path>)" >&2
  exit 1
fi

if [[ ! -d "$PREFIX/drive_c" ]]; then
  echo "Error: Wine prefix not found at $PREFIX (pass --prefix <path>)" >&2
  exit 1
fi

TARGET="$PREFIX/drive_c/Program Files/Equix"
mkdir -p "$TARGET"
rm -rf "$TARGET/ui"
cp -f "$DIST_DIR/Equix.dll" "$TARGET/Equix.dll"
cp -f "$DIST_DIR/WebView2Loader.dll" "$TARGET/WebView2Loader.dll"
cp -r "$DIST_DIR/ui" "$TARGET/ui"

echo "Registering Equix.dll inside $PREFIX..."
WINEPREFIX="$PREFIX" "$WINE_BIN" regsvr32 /s 'C:\Program Files\Equix\Equix.dll'
echo "Equix installed to $TARGET and registered under HKCU."

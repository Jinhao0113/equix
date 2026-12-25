#!/usr/bin/env bash
set -euo pipefail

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

TARGET="$PREFIX/drive_c/Program Files/Equix"
if [[ -f "$TARGET/Equix.dll" && -x "$WINE_BIN" ]]; then
  WINEPREFIX="$PREFIX" "$WINE_BIN" regsvr32 /u /s 'C:\Program Files\Equix\Equix.dll' || true
fi
rm -rf "$TARGET"
echo "Equix uninstalled from $PREFIX."

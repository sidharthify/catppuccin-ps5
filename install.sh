#!/usr/bin/env bash
# Builds the theme from your console's own files and puts it back on there.
# Needs bash, curl, node 22.15 or newer, and an FTP server on the PS5. With
# python and fonttools it also adds Google Sans.
set -euo pipefail
cd "$(dirname "$0")"

if [ $# -lt 1 ]; then
  echo "usage: $0 <console ip> [flavor] [accent]" >&2
  exit 1
fi
FLAVOR="${2:-mocha}"
ACCENT="${3:-lavender}"
FTP="ftp://$1:${FTP_PORT:-2121}"
THEMES=/data/ps5-theme
ID="catppuccin-$FLAVOR-$ACCENT"
WORK=build
RAW=https://raw.githubusercontent.com
PARSER="$RAW/Blaze414/ps5-theme/v2.30/web/js/lib/rco.js"
FONT="$RAW/google/fonts/main/ofl/googlesans/GoogleSans%5BGRAD%2Copsz%2Cwght%5D.ttf"

if ! node -e "process.exit(require('./palettes.json')['$FLAVOR']?.['$ACCENT'] ? 0 : 1)"; then
  echo "no such colors: $FLAVOR $ACCENT, see palettes.json" >&2
  exit 1
fi

list() {
  curl -sf "$FTP$1/" | awk '{print $NF}' | tr -d '\r'
}

fetch() {
  [ -s "$2" ] || curl -fsSL --create-dirs -o "$2" "$1"
}

if ! list "$THEMES" > /dev/null; then
  echo "ps5-theme isn't on the console yet, start it once first" >&2
  exit 1
fi

# While a theme is on, only ps5-theme's copies are the console's originals.
STOCK="$(list "$THEMES/stock" | grep -E '^[0-9]+\.[0-9]+$' | sort -V | tail -1 || true)"
ORIGINALS="${STOCK:+$THEMES/stock/$STOCK}"
if [ -z "$ORIGINALS" ] && [ "$(curl -sf "$FTP$THEMES/active" || echo none)" != none ]; then
  echo "choose No theme in ps5-theme first" >&2
  exit 1
fi

echo "getting the console's files"
ASSETS=/system_ex/vsh_asset
FROM="$ORIGINALS$ASSETS"
for name in $(list "$FROM" | grep -E '^(Sce\.PlayStation\.PUI_UI3\.rco|(bg_(hub_default|NPXS[0-9]+)|Library_BG_[A-Za-z0-9_]+)\.dds\.zst)$'); do
  fetch "$FTP$FROM/$name" "$WORK/original/${STOCK:-system}/assets/$name"
done
fetch "$PARSER" "$WORK/rco.js"

rm -rf "$WORK/theme"
node theme/build.js "$WORK/original/${STOCK:-system}/assets" "$WORK/rco.js" "$WORK/theme" "$FLAVOR" "$ACCENT"

if python3 -c 'import fontTools' 2> /dev/null; then
  for name in SST-Light.otf SST-Bold.otf; do
    fetch "$FTP/preinst/common/font/$name" "$WORK/original/${STOCK:-system}/fonts/$name"
  done
  fetch "$FONT" "$WORK/GoogleSans.ttf"
  python3 theme/fonts.py "$WORK/GoogleSans.ttf" "$WORK/original/${STOCK:-system}/fonts" "$WORK/theme/files/preinst/common/font"
else
  echo "no fonttools, keeping Sony's font"
fi

echo "uploading $ID"
(cd "$WORK/theme" && find . -type f | sed 's|^\./||') | while read -r file; do
  curl -fsS --ftp-create-dirs -T "$WORK/theme/$file" "$FTP$THEMES/themes/$ID/$file"
done
echo "$FLAVOR $ACCENT" | curl -fsS --ftp-create-dirs -T - "$FTP/data/catppuccin-ps5/config"
echo "$ID" | curl -fsS -T - "$FTP$THEMES/active"
echo "done, now restart the console and load ps5-theme and catppuccin-ps5"

#!/usr/bin/env bash
# Render banner.jpg and cover.jpg from render.html. Needs Chrome and Python with Pillow.
set -euo pipefail
cd "$(dirname "$0")"
CHROME="${CHROME:-/c/Program Files/Google/Chrome/Application/chrome.exe}"
PAGE="file:///$(cygpath -m "$PWD/render.html" | sed 's/ /%20/g')"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

shot() { # name, width, height, scale, query
  "$CHROME" --headless=new --disable-gpu --hide-scrollbars --allow-file-access-from-files \
    --user-data-dir="$(cygpath -w "$TMP/profile")" --window-size="$2,$3" --force-device-scale-factor="$4" \
    --virtual-time-budget=4000 --screenshot="$(cygpath -w "$TMP/$1.png")" "$PAGE$5" 2> /dev/null
  python -c "import sys; from PIL import Image; Image.open(sys.argv[1]).convert('RGB').save(sys.argv[2], quality=93)" \
    "$(cygpath -w "$TMP/$1.png")" "$1.jpg"
}
shot banner 1300 372 2 ""
shot cover 1920 1080 1 "?cover"

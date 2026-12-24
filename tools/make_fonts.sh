#!/bin/bash
# Makes the LVGL fonts in core/assets from Urbanist (SIL Open Font License).
# Needs curl, uv, and npx.
set -euo pipefail
cd "$(dirname "$0")/.."
source=https://github.com/google/fonts/raw/main/ofl/urbanist
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

curl -fsSL -o "$work/urbanist.ttf" "$source/Urbanist%5Bwght%5D.ttf"
curl -fsSL -o core/assets/urbanist-license.txt "$source/OFL.txt"
for weight in 400 600; do
  uvx --quiet --from fonttools==4.60.1 fonttools varLib.instancer --quiet \
    -o "$work/$weight.ttf" "$work/urbanist.ttf" "wght=$weight"
done

make_font() {  # size weight ranges
  npx --yes lv_font_conv@1.5.3 --font "$work/$2.ttf" --size "$1" --range "$3" \
    --bpp 4 --no-compress --format lvgl --lv-include lvgl.h \
    --lv-font-name "font_urbanist_$1" -o "core/assets/font_urbanist_$1.c"
  # The converter writes the path of the temporary folder into the file.
  sed -i '' "s|$work/||g" "core/assets/font_urbanist_$1.c"
}
make_font 26 600 0x20-0x7E,0xA0-0x17F,0x218-0x21B,0x2212  # with European letters for city names
make_font 32 600 0x20-0x7E,0xB0,0x2212
make_font 128 400 0x2D,0x30-0x39,0xB0,0x2212  # the hyphen is for "--"

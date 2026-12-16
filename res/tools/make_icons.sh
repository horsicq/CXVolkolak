#!/bin/sh
# Renders CXVolkolak's icons from the SVG sources (macOS 14 or later, which
# draws SVG through AppKit; needs swiftc and iconutil):
#   res/cxvolkolak.svg        -> Windows .ico and the Linux hicolor icons
#   res/macos/cxvolkolak.svg  -> the macOS .icns (wolf on a rounded tile)
# Run from anywhere: sh res/tools/make_icons.sh
set -eu
res=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
swiftc -O "$res/tools/render_svg.swift" -o "$work/render"

# macOS: an .iconset of 16..512 at 1x and 2x, packed by iconutil.
set_dir="$work/cxvolkolak.iconset"
mkdir "$set_dir"
for size in 16 32 128 256 512; do
    "$work/render" "$res/macos/cxvolkolak.svg" "$size" "$set_dir/icon_${size}x${size}.png"
    "$work/render" "$res/macos/cxvolkolak.svg" "$((size * 2))" "$set_dir/icon_${size}x${size}@2x.png"
done
iconutil -c icns -o "$res/macos/cxvolkolak.icns" "$set_dir"

# Linux: hicolor PNGs and the scalable SVG.
for size in 16 20 24 32 48 64 128 256 512; do
    mkdir -p "$res/linux/hicolor/${size}x${size}/apps"
    "$work/render" "$res/cxvolkolak.svg" "$size" "$res/linux/hicolor/${size}x${size}/apps/cxvolkolak.png"
done
cp "$res/cxvolkolak.svg" "$res/linux/hicolor/scalable/apps/cxvolkolak.svg"

# Windows: one .ico of PNG images, 16..256.
ico_sizes="16 20 24 32 40 48 64 256"
for size in $ico_sizes; do "$work/render" "$res/cxvolkolak.svg" "$size" "$work/ico_$size.png"; done
WORK="$work" python3 -I - "$res/windows/cxvolkolak.ico" $ico_sizes <<'PY'
import struct, sys, os
out, sizes = sys.argv[1], [int(s) for s in sys.argv[2:]]
work = os.environ["WORK"]
images = [open(f"{work}/ico_{s}.png", "rb").read() for s in sizes]
data = struct.pack("<HHH", 0, 1, len(images))
offset = 6 + 16 * len(images)
for size, png in zip(sizes, images):
    side = 0 if size >= 256 else size
    data += struct.pack("<BBBBHHII", side, side, 0, 0, 1, 32, len(png), offset)
    offset += len(png)
open(out, "wb").write(data + b"".join(images))
PY
echo "icons written to $res"

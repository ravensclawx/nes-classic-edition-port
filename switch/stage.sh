#!/bin/bash
# Lays out the SD card folder for the Switch build, from your own extracted
# NES Classic firmware (reference/rootfs) and the decompiled menu scripts
# (reference/decompiled). Copy the result's contents to the SD card root, or
# point an emulator's SD folder at it.
#
#   switch/stage.sh [OUT]      (default: switch/sd)
#
# The output holds Nintendo's files: keep it to yourself.
set -euo pipefail
cd "$(dirname "$0")/.."
OUT=${1:-switch/sd}
APP=$OUT/switch/clover-nes
mkdir -p "$APP/rootfs/usr/share" "$APP/data"
cp engine/build-switch/clover-nes.nro "$APP/"
for d in clover-ui games/nes/kachikachi legal; do
  mkdir -p "$APP/rootfs/usr/share/$(dirname $d)"
  rsync -a --delete "reference/rootfs/usr/share/$d/" "$APP/rootfs/usr/share/$d/"
done
if [ -f reference/rootfs/usr/share/kachikachi/fds_bios.bin ]; then
  mkdir -p "$APP/rootfs/usr/share/kachikachi"
  cp reference/rootfs/usr/share/kachikachi/fds_bios.bin "$APP/rootfs/usr/share/kachikachi/"
fi
rsync -a --delete reference/decompiled/ "$APP/decompiled/"
du -sh "$APP"

#!/usr/bin/env bash
# Pi4000: the update package next to the full image.
#
#   scripts/make-update.sh [work/out/Pi4000vX.XX.img]
#     -> work/out/Pi4000vX.XX-update.zip
#
# It holds the files of the image's boot partition (PI4000-BOOT): kernels,
# initramfs, Pi firmware, device trees. Copied over the boot partition of a
# working card, they bring it to the new version without flashing - the
# data partition (PI4000, the user's files) is not touched.
#
# Not in it, so the user's settings stay: config.txt (the F11 menu writes
# the HDMI and TV settings into it) and floppy.txt. If config.txt changed
# since the last tag, the script says so: then the release text must tell
# what to change by hand, or the change needs the full image.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
VERSION="$(tr -d ' \r\n' < "$ROOT/VERSION")"
IMG="${1:-$ROOT/work/out/Pi4000v${VERSION}.img}"
ZIP="${IMG%.img}-update.zip"
[[ -f "$IMG" ]] || { echo "make-update: $IMG missing (scripts/make-image.sh first)" >&2; exit 1; }
for c in mcopy zip; do command -v "$c" >/dev/null || { echo "make-update: $c missing" >&2; exit 1; }; done

W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
P1="$IMG@@$((1024 * 1024))"                   # the boot partition starts at 1 MiB
mkdir -p "$W/PI4000-BOOT"
mcopy -s -n -i "$P1" '::*' "$W/PI4000-BOOT/"
rm -f "$W/PI4000-BOOT/config.txt" "$W/PI4000-BOOT/floppy.txt"
for f in kernel-pi3.img kernel-pi4.img initramfs; do
    [[ -f "$W/PI4000-BOOT/$f" ]] || { echo "make-update: $f not in the image" >&2; exit 1; }
done

cat > "$W/UPDATE.txt" <<TEXT
Pi4000 v${VERSION} - update package
===================================

For a card that already runs Pi4000. Your files and settings stay as they are.

1. Switch the Pi off and put the SD card into the PC.
2. Open the drive PI4000-BOOT (the small one, about 256 MB -
   not the drive PI4000 with your Amiga files).
3. Copy everything from the folder PI4000-BOOT of this package onto that
   drive and allow it to replace the files that are there.
4. Card back into the Pi, power on. The welcome window and the F11 menu
   show v${VERSION}.

config.txt and floppy.txt are not in the package, so your HDMI and TV
settings stay. New starter files for the drive PI4000 (for example in
amiga/hdd/tools) come only with the full image.

If anything goes wrong, write the full image Pi4000v${VERSION}.img.xz to the card.
TEXT
printf '%s' "$(sed 's/$/\r/' "$W/UPDATE.txt")" > "$W/UPDATE.txt.crlf" && mv "$W/UPDATE.txt.crlf" "$W/UPDATE.txt"

rm -f "$ZIP"
(cd "$W" && zip -q -r -9 -X "$ZIP" UPDATE.txt PI4000-BOOT)
echo "Update package: $ZIP ($(du -k "$ZIP" | cut -f1) KB)"

# config.txt changed since the last release? Then the package alone is not enough.
LAST=$(git -C "$ROOT" describe --tags --abbrev=0 --match 'v[0-9]*' 2>/dev/null || true)
if [[ -n "$LAST" ]] && ! git -C "$ROOT" diff --quiet "$LAST" -- image/config.txt image/floppy.txt; then
    echo "NOTE: image/config.txt or floppy.txt changed since $LAST - the update package does not carry it:"
    git -C "$ROOT" diff --stat "$LAST" -- image/config.txt image/floppy.txt
fi

#!/bin/bash
# Make a disk image with LibreVentoy on it, the way a user would, and copy ISOs to it.
# Usage: sudo test/make-stick.sh INSTALLER.tar.gz IMAGE MBR|GPT ISO...
# Needs losetup, udev, fdisk or parted, and /dev/fuse.
set -euo pipefail
installer=$(realpath "$1") image=$(realpath -m "$2") style=$3; shift 3
size=$(du -cLm "$@" | tail -1 | cut -f1)
truncate -s "$((size + 300))M" "$image"
work=$(mktemp -d)
loop=$(losetup -P -f --show "$image")
trap 'umount "$work/mnt" 2>/dev/null || true; losetup -d "$loop"; rm -rf "$work"' EXIT
tar xzf "$installer" -C "$work"
pkg=$(echo "$work"/libreventoy-*)
option=; [ "$style" = GPT ] && option=-g
(cd "$pkg" && printf 'y\ny\n' | sh LibreVentoy2Disk.sh -i $option "$loop")
udevadm settle
mkdir "$work/mnt"
"$pkg/tool/x86_64/mount.exfat-fuse" "${loop}p1" "$work/mnt"
cp -L "$@" "$work/mnt/"
sync

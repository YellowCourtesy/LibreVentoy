#!/bin/bash
# Check what is in the editions NoClosedBlobs and Ultraparanoia: which files are
# missing, and that nothing else differs from the normal packages.
# Usage: test/editions.sh FOLDER_WITH_PACKAGES
# Needs mtools, unzip and xz.
set -euo pipefail
export MTOOLS_SKIP_CHECK=1 LC_ALL=C
packages=$(realpath "$1")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work"

open_package() { # open_package EDITION KIND: into KIND.EDITION, and its boot partition into KIND.EDITION/stick
    local d=$2.$1 file
    # The normal package has only the version in its name.
    if [ "$1" = Full ]; then file=$(ls "$packages"/LibreVentoy-[0-9]*-"$2".*)
    else file=$(ls "$packages"/LibreVentoy-"$1"-*-"$2".*); fi
    mkdir "$d"
    case $file in
        *.zip) unzip -q "$file" -d "$d" ;;
        *) tar xzf "$file" -C "$d" ;;
    esac
    mv "$d"/LibreVentoy-*/* "$d/"
    rmdir "$d"/LibreVentoy-*/
    xz -dc "$d/ventoy/ventoy.disk.img.xz" > "$d.img"
    rm "$d/ventoy/ventoy.disk.img.xz"
    mkdir "$d/stick"
    mcopy -s -m -Q -i "$d.img" ::/ "$d/stick"
}

compare() { # compare KIND EDITION, with the expected differences on stdin
    # Exit code 1 of diff only means that there are differences.
    diff -rq "$1.Full" "$1.$2" | sed -E "s/^Files $1\.Full\/(.*) and .*/changed \1/; s/^Only in $1\.Full\/?(.*): (.*)/missing \1\/\2/; s/^Only in $1\.$2\/?(.*): (.*)/added \1\/\2/" |
        sort > found || true
    sort > expected
    if ! diff expected found; then
        echo "$1, $2: not the expected differences (< expected, > found)" >&2
        exit 1
    fi
    echo "ok    $1, $2"
}

for kind in linux windows; do
    open_package Full $kind
    open_package NoClosedBlobs $kind
    compare $kind NoClosedBlobs <<'END'
added ventoy/edition
changed stick/grub/grub.cfg
changed stick/grub/themes/ventoy/theme.txt
missing stick/ventoy/common_bootmgr.xz
END
done

open_package Ultraparanoia linux
{
    # Only a signed package has this list.
    [ ! -e linux.Full/stick/EFI/BOOT/fbx64.lst ] || echo 'missing stick/EFI/BOOT/fbx64.lst'
    cat <<'END'
added ventoy/edition
changed stick/EFI/BOOT/BOOTX64.EFI
changed stick/grub/grub.cfg
changed stick/grub/themes/ventoy/theme.txt
missing stick/EFI/BOOT/fbx64.efi
missing stick/EFI/BOOT/grubx64_real.efi
missing stick/EFI/BOOT/mmx64.efi
missing stick/ventoy/7z
missing stick/ventoy/common_bootmgr.xz
missing stick/ventoy/dragonfly.mfs.xz
missing stick/ventoy/vtoyjump32.exe
missing stick/ventoy/vtoyjump64.exe
END
} | compare linux Ultraparanoia
cmp linux.Full/stick/EFI/BOOT/grubx64_real.efi linux.Ultraparanoia/stick/EFI/BOOT/BOOTX64.EFI
[ "$(ls "$packages"/LibreVentoy-*Ultraparanoia*)" = "$(ls "$packages"/LibreVentoy-Ultraparanoia-*-linux.tar.gz)" ]

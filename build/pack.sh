#!/bin/bash
# Pack the installers: LibreVentoy-VERSION-linux.tar.gz and
# LibreVentoy-VERSION-windows.zip. The programs get their names here. In the
# repository they have the names that Ventoy gave them.
# Usage: pack.sh TREE OUTPUT_FOLDER
# TREE is a copy of this repository with the build results copied over it. If
# it has fbx64.sig, the proof from sign-list.py, the package is a signed one.
# With EDITION=MicrosoftBootmgr it adds a file, and with EDITION=Ultraparanoia it
# leaves files out, see "Editions" in README.md. The name of the edition is then
# in the file names.
# With LIST_ONLY=1 the only output is fbx64.list, which is what to sign.
# Runs in the "pack" container. It does the same as INSTALL/ventoy_pack.sh for
# the parts that can be built from source, but needs no root and no loop device,
# and gives the same result for the same input.
set -euo pipefail
: "${SOURCE_DATE_EPOCH:?}"
export LC_ALL=C TZ=UTC SOURCE_DATE_EPOCH
umask 022
here=$(cd "$(dirname "$0")" && pwd)
tree=$(cd "$1" && pwd)
mkdir -p "$2"
out=$(cd "$2" && pwd)
inst=$tree/INSTALL
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

edition=${EDITION:-}
case $edition in ''|MicrosoftBootmgr|Ultraparanoia) ;; *) echo "unknown edition: $edition" >&2; exit 1 ;; esac
paranoid=; [ "$edition" != Ultraparanoia ] || paranoid=1

xz32() { xz --check=crc32 -c "$1"; }
tarball() { # tarball FILE FOLDER_TO_START_IN NAME
    tar --sort=name --owner=0 --group=0 --numeric-owner --mode=u=rwX,go=rX --mtime="@$SOURCE_DATE_EPOCH" \
        -C "$2" -cf - "$3" | gzip -9n > "$1"
}

version=$(sed -n 's/^set VENTOY_VERSION="\(.*\)"$/\1/p' "$inst/grub/grub.cfg")
# The release of Ventoy, "-" and the version of LibreVentoy
read -r base _ < "$here/ventoy-base"
[[ $version =~ ^[0-9.]+-[0-9]+\.[0-9]+$ && ${version%-*} = "${base#v}" ]] || { echo "bad version: $version" >&2; exit 1; }

bash "$here/pack-cpio.sh" "$tree"

### The 32 MB boot partition ###
esp=$work/esp
mkdir -p "$esp/grub" "$esp/ventoy" "$esp/EFI/BOOT" "$esp/tool"
cp -r "$inst/grub/." "$esp/grub/"
rm -r "$esp/grub/help" "$esp/grub/menu"
if [ -n "$edition" ]; then
    # The menu shows the edition, below the name and in text mode.
    sed -i "s/VTOY_TEXT_MENU_VER=\"LibreVentoy /VTOY_TEXT_MENU_VER=\"LibreVentoy-$edition /" "$esp/grub/grub.cfg"
    [ "$(grep -c "LibreVentoy-$edition " "$esp/grub/grub.cfg")" = 5 ]
    printf '\n+ label {\n  left = 0\n  top = 22%%\n  width = 100%%\n  align = "center"\n  text = "%s"\n  color = "#cdd6f4"\n}\n' \
        "$edition" >> "$esp/grub/themes/ventoy/theme.txt"
fi
rm -f "$esp"/grub/i386-pc/*.img
tarball "$esp/grub/help.tar.gz" "$inst/grub" ./help
# The menu shows when the list of known ISO files was updated, as day/month/year.
iso_date=$(sed -n '1,9s|^# Updated: \([0-9]\{4\}\)-\([0-9][0-9]\)-\([0-9][0-9]\)$|\3/\2/\1|p' "$inst/ventoy/iso_known.txt")
[ -n "$iso_date" ] || { echo "no date in iso_known.txt" >&2; exit 1; }
mkdir "$work/lang"
cp -r "$inst/grub/menu" "$work/lang/"
for f in "$work"/lang/menu/*.json; do
    grep -q '"VTLANG_ISO_LIST_DATE": ".*@ISO_LIST_DATE@' "$f" || { echo "no place for the date in $f" >&2; exit 1; }
    sed -i "s|@ISO_LIST_DATE@|$iso_date|" "$f"
done
tarball "$esp/grub/menu.tar.gz" "$work/lang" ./menu

# The language menu, as ventoy_pack.sh makes it: Chinese first, the rest sorted.
lang_entry() {
    title=$(sed -n 's/.*"VTLANG_LANGUAGE_NAME"[^"]*"\([^"]*\)".*/\1/p' "$inst/grub/menu/$1.json")
    [ -n "$title" ] || { echo "no language name in $1.json" >&2; exit 1; }
    printf 'menuentry "%s  -  %s" --class=menu_lang_item --class=debug_menu_lang --class=F5tool {\n    vt_load_menu_lang %s\n}\n' "$1" "$title" "$1"
}
{
    lang_entry zh_CN
    for f in "$inst"/grub/menu/*.json; do
        l=$(basename "$f" .json)
        [ "$l" = zh_CN ] || lang_entry "$l"
    done
    # shellcheck disable=SC2016
    printf 'menuentry "$VTLANG_RETURN_PREVIOUS" --class=vtoyret VTOY_RET {\n        echo "Return ..."\n}\n'
} >> "$esp/grub/menulang.cfg"

# Named one by one, so that a missing file stops the script.
for f in ipxe.krn iso9660_{aa64,ia32,x64}.efi memdisk udf_{aa64,ia32,x64}.efi \
         ventoy.cpio ventoy_unix.cpio ventoy_efiboot.img.xz ventoy_{aa64,ia32,x64}.efi ventoy_{arm64,mips64,x86}.cpio \
         vtoyutil_{aa64,ia32,x64}.efi vtloopex.cpio wimboot.i386.efi.xz wimboot.x86_64.xz; do
    cp "$inst/ventoy/$f" "$esp/ventoy/"
done

# Ultraparanoia has nothing from Microsoft's compiler, which adds parts of its
# own library, and not DragonFly's start disk, which has libraries of its ISO.
# grub.cfg looks for these files and says so when one is missing.
if [ -z "$paranoid" ]; then
    cp "$inst"/ventoy/{dragonfly.mfs.xz,vtoyjump32.exe,vtoyjump64.exe} "$esp/ventoy/"
    for b in 64 32; do
        mkdir -p "$esp/ventoy/7z/$b"
        xz32 "$inst/ventoy/7z/$b/7za.exe" > "$esp/ventoy/7z/$b/7za.xz"
    done
fi

# The boot configuration for WinPE ISOs.
python3 "$here/bcd/make-bcd.py" "$here/bcd/common_bcd.txt" "$work/common_bcd"
xz32 "$work/common_bcd" > "$esp/ventoy/common_bcd.xz"
# Microsoft's boot manager, from microsoft/fetch.sh. Its source is closed, so only
# one edition has it. Compressed again here, so that the result does not depend on
# the xz version of the computer it ran on.
if [ "$edition" = MicrosoftBootmgr ]; then
    xz -dc "$inst/ventoy/common_bootmgr.xz" > "$work/common_bootmgr"
    xz32 "$work/common_bootmgr" > "$esp/ventoy/common_bootmgr.xz"
fi

# Secure Boot, see SecureBoot.md. BOOTX64.EFI is Rocky Linux's shim, signed by
# Microsoft. It starts fbx64.efi, which starts GRUB. The user accepts the hash
# of fbx64.efi once, with mmx64.efi. The hashes of all other EFI files are in
# fbx64.lst, with the proof that LibreVentoy's workflow made it. In a package
# that is not signed they are in fbx64.efi itself. The 32-bit and ARM64 files
# have no Secure Boot support, so there the firmware starts GRUB itself.
# Ultraparanoia does the same on x86-64, without the files from Rocky Linux.
if [ -n "$paranoid" ]; then
    cp "$inst/EFI/BOOT/grubx64_real.efi" "$esp/EFI/BOOT/BOOTX64.EFI"
else
    cp "$inst"/EFI/BOOT/{BOOTX64.EFI,mmx64.efi,fbx64.efi,grubx64_real.efi} "$esp/EFI/BOOT/"
    xz -dc "$esp/ventoy/wimboot.x86_64.xz" > "$work/wimboot.x86_64"
    python3 "$here/shim-hashes.py" list "$work/fbx64.list" "$esp/EFI/BOOT/grubx64_real.efi" \
        "$esp"/ventoy/{iso9660,udf,ventoy,vtoyutil}_x64.efi "$work/wimboot.x86_64"
    if [ -n "${LIST_ONLY:-}" ] || [ -f "$tree/fbx64.sig" ]; then
        python3 "$here/shim-hashes.py" same "$esp/EFI/BOOT/fbx64.efi" "$here/fbx64.sha256"
        if [ -n "${LIST_ONLY:-}" ]; then
            cp "$work/fbx64.list" "$out/"
            exit 0
        fi
        python3 "$here/shim-hashes.py" signed "$work/fbx64.list" "$tree/fbx64.sig" "$esp/EFI/BOOT/fbx64.lst"
    else
        python3 "$here/shim-hashes.py" unsigned "$esp/EFI/BOOT/fbx64.efi" "$work/fbx64.list"
    fi
fi
cp "$inst/EFI/BOOT/grubia32_real.efi" "$esp/EFI/BOOT/BOOTIA32.EFI"
cp "$inst/EFI/BOOT/BOOTAA64.EFI" "$esp/EFI/BOOT/BOOTAA64.EFI"
cp "$inst/EFI/BOOT/BOOTMIPS.EFI" "$esp/EFI/BOOT/BOOTMIPS.EFI"

# ventoy_check_official_device() in ventoy_cmd.c refuses to start if the
# aarch64 file is missing. Upstream puts the first 16 KB of vtoycli in all
# three. Nothing runs them.
for a in i386 x86_64 aarch64; do
    echo "Marker file. Ventoy's GRUB checks that it exists." > "$esp/tool/mount.exfat-fuse_$a"
done
cp "$inst/tool/create_ventoy_iso_part_dm.sh" "$esp/tool/"
# The Windows files that a third party copied (mark t) go into a file of their own,
# which is a tenth of the size.
sed '/^[0-9a-f]\{40,64\} t /d' "$inst/ventoy/iso_known.txt" > "$esp/ventoy/iso_known.txt"
python3 "$here/iso-copy.py" "$inst/ventoy/iso_known.txt" "$esp/ventoy/iso_copy.bin"

# The log of the last 16 starts, 32 KB for each. GRUB can only write into a file
# that exists, in one piece: GRUB2/MOD_SRC/grub-2.04/grub-core/ventoy/ventoy_bootlog.c
head -c 524288 /dev/zero | tr '\0' '\n' > "$esp/boot_log.txt"

# The checksums that the menu saves after its check, one sector for each of 512
# ISO files: GRUB2/MOD_SRC/grub-2.04/grub-core/ventoy/ventoy_isocheck.c
head -c 262144 /dev/zero | tr '\0' '\n' > "$esp/iso_sums.txt"

find "$esp" -exec touch -d "@$SOURCE_DATE_EPOCH" {} +
img=$work/ventoy.disk.img
truncate -s 32M "$img"
# Format options from format_ventoy_disk_mbr() in ventoy_lib.sh, plus a fixed
# serial number, the sector count of a disk and the position of the partition.
mkfs.vfat -F 16 -n VTOYEFI -s 1 -i 56454e54 --invariant "$img" > /dev/null
export MTOOLS_SKIP_CHECK=1
# grub.cfg first, so that it is at the front of the partition.
mmd -i "$img" ::/grub
mcopy -m -i "$img" "$esp/grub/grub.cfg" ::/grub/
(cd "$esp" && find . -mindepth 1 | sort) | while read -r p; do
    p=${p#./}
    case $p in grub|grub/grub.cfg) continue ;; esac
    if [ -d "$esp/$p" ]; then mmd -i "$img" "::/$p"; else mcopy -m -i "$img" "$esp/$p" "::/$p"; fi
done
[ "$(mshowfat -i "$img" ::/boot_log.txt | grep -o '<[0-9]*-[0-9]*>' | wc -l)" = 1 ]

### The installer ###
dir=LibreVentoy-${edition:+$edition-}$version
pkg=$work/$dir
mkdir -p "$pkg/boot" "$pkg/ventoy" "$pkg/tool"
echo "$version" > "$pkg/ventoy/version"
cp "$inst/ventoy/iso_known.txt" "$pkg/ventoy/"
python3 "$here/iso-keys.py" "$pkg/ventoy/iso_keys.txt"
python3 "$here/iso-newer.py" "$pkg/ventoy/iso_newer.txt"
# Only the installers show the name "Standard".
echo "${edition:-Standard}" > "$pkg/ventoy/edition"
xz32 "$img" > "$pkg/ventoy/ventoy.disk.img.xz"

# boot.img and core.img, as grub-bios-setup writes them to a hard disk. The two
# bytes at 0x66 (GRUB_BOOT_MACHINE_DRIVE_CHECK in include/grub/i386/pc/boot.h)
# become no-ops, for BIOSes that report the wrong drive. The optional
# Reed-Solomon copy of core.img is left out.
cp "$inst/grub/i386-pc/boot.img" "$pkg/boot/boot.img"
[ "$(od -An -tx1 -j102 -N1 "$pkg/boot/boot.img")" = " eb" ] || { echo "boot.img is not as expected" >&2; exit 1; }
printf '\x90\x90' | dd of="$pkg/boot/boot.img" bs=1 seek=102 conv=notrunc status=none
# On a hard disk the partition table is at 0x1be. boot.img has its code for
# floppy drives there, which the web and Windows installers would copy as
# partitions 3 and 4.
dd if=/dev/zero of="$pkg/boot/boot.img" bs=1 seek=446 count=64 conv=notrunc status=none
xz32 "$inst/grub/i386-pc/core.img" > "$pkg/boot/core.img.xz"
[ "$(stat -c %s "$inst/grub/i386-pc/core.img")" -le $((2014 * 512)) ] || { echo "core.img is too large" >&2; exit 1; }

cp "$inst"/tool/{ventoy_lib.sh,create_ventoy_iso_part_dm.sh} "$pkg/tool/"
cp "$inst/tool/VentoyWorker.sh" "$pkg/tool/LibreVentoyWorker.sh"
for a in i386 x86_64 aarch64 mips64el; do
    mkdir "$pkg/tool/$a"
    cp "$inst/tool/$a/xzcat" "$pkg/tool/$a/"
    for f in ash hexdump mkexfatfs mount.exfat-fuse vtoycli Plugson V2DServer vlnk; do
        xz32 "$inst/tool/$a/$f" > "$pkg/tool/$a/$f.xz"
    done
    for g in gtk3 qt5; do cp "$inst/tool/$a/Ventoy2Disk.$g" "$pkg/tool/$a/LibreVentoy2Disk.$g"; done
    cp "$inst/VentoyGUI.$a" "$pkg/LibreVentoyGUI.$a"
done
# There is no GTK 2 program for ARM64 and MIPS64.
for a in i386 x86_64; do cp "$inst/tool/$a/Ventoy2Disk.gtk2" "$pkg/tool/$a/LibreVentoy2Disk.gtk2"; done
cp "$inst/tool/distro_gui_type.json" "$tree/LANGUAGES/languages.json" "$pkg/tool/"
cp "$inst/tool/VentoyGTK.glade" "$pkg/tool/LibreVentoyGTK.glade"

# The pages of VentoyWeb.sh, as LinuxGUI/language.sh and ventoy_pack.sh make them.
cp -r "$tree/LinuxGUI/WebUI" "$pkg/"
sed -i 's/.*SCRIPT_DEL_THIS \(.*\)/\1/g' "$pkg/WebUI/index.html"
python3 "$here/check-languages.py" "$tree/LANGUAGES/languages.json"
{ echo "var vtoy_language_data = "; cat "$tree/LANGUAGES/languages.json"; echo ";"; } |
    sed 's/\r$//' > "$pkg/WebUI/static/js/languages.js"

# The pages of VentoyPlugson.sh, as Plugson/pack.sh makes them, but with the
# version instead of the date.
mkdir "$work/plugson"
cp -r "$tree/Plugson/www" "$work/plugson/"
www=$work/plugson/www
sed -i -e "s#.*plugson_build_date.*#                <b id=\"plugson_build_date\">$version</b>#" \
    -e "s/?v=[0-9][0-9]*/?v=$version/g" "$www/index.html"
printf '%s' "$version" > "$www/buildtime"
for d in help menu; do
    # The first five letters of each name, such as en_US.
    (cd "$inst/grub/$d" && printf '%.5s' *) > "$www/${d}list"
done
chmod -R u=rwX,go=rX "$www"
tar --format=gnu --sort=name --owner=0 --group=0 --numeric-owner --mtime="@$SOURCE_DATE_EPOCH" \
    -C "$work/plugson" -cf "$work/www.tar" www
xz32 "$work/www.tar" > "$pkg/tool/plugson.tar.xz"

cp "$inst"/{CreatePersistentImg.sh,ExtendPersistentImg.sh,README} "$pkg/"
for f in Ventoy2Disk VentoyWeb VentoyPlugson; do cp "$inst/$f.sh" "$pkg/Libre$f.sh"; done
cp "$tree/Vlnk/VentoyVlnk.sh" "$pkg/LibreVentoyVlnk.sh"
cp -r "$inst/plugin" "$pkg/"
cp "$tree/COPYING" "$pkg/"
# Several of the licenses ask for their text in every copy. Without those of the
# parts that REMOVED.md lists as removed.
cp -r "$tree/License" "$pkg/"
rm "$pkg"/License/license-{imdisk,PorteusKiosk,tinycore}.txt
sed -i 's/\r$//' "$pkg"/*.sh "$pkg"/tool/*.{sh,glade,json}
find "$pkg" -type d -exec chmod 755 {} +
find "$pkg" -type f -exec chmod 644 {} +
chmod 755 "$pkg"/*.sh "$pkg"/LibreVentoyGUI.* "$pkg"/tool/*.sh "$pkg"/tool/*/{xzcat,LibreVentoy2Disk.*}

tarball "$out/$dir-linux.tar.gz" "$work" "$dir"

[ -z "$paranoid" ] || exit 0

### The installer for Windows ###
# LibreVentoy2Disk.exe runs on every x86 PC. The programs in altexe/ are for the
# other machines.
rm -r "$pkg/WebUI" "$pkg"/*.sh "$pkg"/LibreVentoyGUI.* "$pkg/README"
cp "$pkg/tool/plugson.tar.xz" "$tree/LANGUAGES/languages.json" "$pkg/ventoy/"
rm -r "$pkg/tool"
mkdir "$pkg/altexe"
cp "$inst/FOR_X64_ARM.txt" "$pkg/"
for f in Ventoy2Disk VentoyPlugson VentoyVlnk; do cp "$inst/$f.exe" "$pkg/Libre$f.exe"; done
for f in Ventoy2Disk_X64 Ventoy2Disk_ARM64 VentoyPlugson_X64; do cp "$inst/$f.exe" "$pkg/altexe/Libre$f.exe"; done
python3 "$here/make-zip.py" "$pkg" "$out/$dir-windows.zip"

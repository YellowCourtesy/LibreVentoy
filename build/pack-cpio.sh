#!/bin/bash
# Pack ventoy.cpio, ventoy_x86.cpio, ventoy_arm64.cpio and ventoy_mips64.cpio,
# the files Ventoy adds to the initramfs of a Linux ISO, ventoy_unix.cpio, the kernel modules for BSD
# ISOs, and vtloopex.cpio, the kernel modules for small Linux distributions.
# Same content as IMG/mkcpio.sh, Unix/pack_unix.sh and IMG/mkloopex.sh make, but
# the result depends only on the input: fixed order and times, no inode numbers.
# Usage: pack-cpio.sh TREE
# TREE is a copy of this repository with the build results copied over it.
# The archives are written to TREE/INSTALL/ventoy.
set -euo pipefail
: "${SOURCE_DATE_EPOCH:?}"
export LC_ALL=C TZ=UTC
umask 022
root=$(cd "$1" && pwd)
img=$root/IMG
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

pack() { # pack FOLDER ARCHIVE
    find "$1" -exec touch -h -d "@$SOURCE_DATE_EPOCH" {} +
    find "$1" | sort | cpio -o -H newc --owner=0:0 --reproducible --quiet > "$2"
}
compress() { xz --check=crc32 "$@"; }
finish() { # finish FOLDER ARCHIVE: put the tools in an archive of their own
    cd "$1/ventoy"
    pack ./tool "$work/tool.cpio"
    compress "$work/tool.cpio"
    rm -r tool
    mv "$work/tool.cpio.xz" .
    cd ..
    pack . "$work/$2"
}

# ventoy.cpio: scripts only
cp -r "$img/cpio" "$work/all"
cd "$work/all"
ln -sf sbin/init init
ln -sf sbin/init linuxrc
chmod -R 777 sbin ventoy
cd ventoy
for d in loop hook; do
    pack "./$d" "$work/$d.cpio"
    compress "$work/$d.cpio"
    rm -r "$work/all/ventoy/$d"
    mv "$work/$d.cpio.xz" .
done
compress ventoy_chain.sh ventoy_loop.sh
cd ..
pack . "$work/ventoy.cpio"

# ventoy_x86.cpio: programs for i386 and x86_64
cp -r "$img/cpio_x86" "$work/x86"
cd "$work/x86/ventoy"
cp "$root"/DMSETUP/dmsetup{32,64} "$root"/SQUASHFS/unsquashfs_{32,64} \
   "$root"/FUSEISO/vtoy_fuse_iso_{32,64} "$root"/VBLADE/vblade-master/vblade_{32,64} \
   "$root"/LZIP/lunzip{32,64} "$root"/ZSTD/zstdcat{,64} \
   "$root"/cryptsetup/veritysetup{32,64} tool/
mkdir -p tool/vtoytool/00
cp "$root"/VtoyTool/vtoytool/00/vtoytool_{32,64} tool/vtoytool/00/
chmod -R 777 .
finish "$work/x86" ventoy_x86.cpio

# ventoy_arm64.cpio: programs for ARM64. The scripts are the ones for x86.
cp -r "$img/cpio_arm64" "$work/arm64"
cd "$work/arm64/ventoy"
cp "$img"/cpio_x86/ventoy/tool/*.sh "$root/DMSETUP/dmsetupaa64" "$root/SQUASHFS/unsquashfs_aa64" \
   "$root/FUSEISO/vtoy_fuse_iso_aa64" "$root/VBLADE/vblade-master/vblade_aa64" \
   "$root/LZIP/lunzipaa64" "$root/ZSTD/zstdcataa64" tool/
mkdir -p tool/vtoytool/00
cp "$root/VtoyTool/vtoytool/00/vtoytool_aa64" tool/vtoytool/00/
chmod -R 777 .
finish "$work/arm64" ventoy_arm64.cpio

# ventoy_mips64.cpio: programs for MIPS64. Upstream has no more than these.
cp -r "$img/cpio_mips64" "$work/mips64"
cd "$work/mips64/ventoy"
cp "$img"/cpio_x86/ventoy/tool/*.sh "$root/DMSETUP/dmsetupm64e" tool/
mkdir -p tool/vtoytool/00
cp "$root/VtoyTool/vtoytool/00/vtoytool_m64e" tool/vtoytool/00/
chmod -R 777 .
finish "$work/mips64" ventoy_mips64.cpio

# ventoy_unix.cpio: GRUB reads the modules from it
mkdir "$work/unix"
cp -r "$root/Unix/ventoy_unix" "$work/unix/"
rm -r "$work/unix/ventoy_unix/DragonFly"
cd "$work/unix"
pack ./ventoy_unix "$work/ventoy_unix.cpio"

# vtloopex.cpio: one archive for each distribution
mkdir "$work/loopex"
cd "$img/vtloopex"
for d in *; do
    mkdir "$work/loopex/$d"
    tar --format=gnu --sort=name --owner=0 --group=0 --numeric-owner --mode=u=rwX,go=rX \
        --mtime="@$SOURCE_DATE_EPOCH" -C "$d" -cf - vtloopex | compress -c > "$work/loopex/$d/vtloopex.tar.xz"
done
cd "$work/loopex"
pack . "$work/vtloopex.cpio"

mkdir -p "$root/INSTALL/ventoy"
cp "$work"/ventoy{,_x86,_arm64,_mips64,_unix}.cpio "$work/vtloopex.cpio" "$root/INSTALL/ventoy/"

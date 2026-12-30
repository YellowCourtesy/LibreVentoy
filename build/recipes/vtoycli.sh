# Usage: vtoycli.sh 64|32|aa64|m64e
# vtoycli, which the installer uses to read and change Ventoy's partition. It
# includes the FAT library in vtoycli/fat_io_lib.
case $1 in 64) inst=x86_64 ;; 32) inst=i386 ;; aa64) inst=aarch64 ;; m64e) inst=mips64el ;; esac
inst=$OUT/INSTALL/tool/$inst
mkdir -p "$inst"
cp -r /src/vtoycli /src/StickCheck .
cd vtoycli
musl-gcc -static -s -Os -D_FILE_OFFSET_BITS=64 -Ifat_io_lib/release -I../StickCheck \
    ../StickCheck/{stickcheck,isocheck,isomount}.c vtoystickcheck.c vtoyisocheck.c vtoycli.c vtoyfat.c vtoygpt.c crc32.c partresize.c fat_io_lib/release/fat*.c -o "$inst/vtoycli"

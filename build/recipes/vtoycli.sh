# Usage: vtoycli.sh 64|32
# vtoycli, which the installer uses to read and change Ventoy's partition. It
# includes the FAT library in vtoycli/fat_io_lib.
if [ "$1" = 64 ]; then inst=$OUT/INSTALL/tool/x86_64; else inst=$OUT/INSTALL/tool/i386; fi
mkdir -p "$inst"
cp -r /src/vtoycli .
cd vtoycli
musl-gcc -static -s -Os -D_FILE_OFFSET_BITS=64 -Ifat_io_lib/release \
    vtoycli.c vtoyfat.c vtoygpt.c crc32.c partresize.c fat_io_lib/release/fat*.c -o "$inst/vtoycli"

# wimboot 2.7.3 from ipxe.org, with Ventoy's version on top. Ventoy's copy lacks
# prefix.S, startup.S and callback.S, so those three come from the official source.
tar -xf /dl/wimboot-2.7.3.tar.gz
cp -a /src/wimboot/wimboot-2.7.3/src wimboot-2.7.3/
cd wimboot-2.7.3/src
make clean
# Ventoy's edits to wim.c mix tabs and spaces, which GCC 8 reports as an error.
make -j"$(nproc)" EXTRA_CFLAGS=-Wno-misleading-indentation wimboot.x86_64 wimboot.i386.efi
xz --check=crc32 wimboot.x86_64 wimboot.i386.efi
mkdir -p "$OUT/INSTALL/ventoy"
cp wimboot.x86_64.xz wimboot.i386.efi.xz "$OUT/INSTALL/ventoy/"

# Usage: small-tools.sh 64|32|aa64|m64e
# Ventoy's own small programs, and small ones by others whose complete source
# is in this repository. The original build commands are in the build.sh or
# build.txt next to each source. They used dietlibc for most of these; here it
# is musl for all.
bits=$1
case $bits in
    64)   arch=VTOY_X86_64 cpio=cpio_x86   lz4=lz4cat64   zstd=zstdcat64 ;;
    32)   arch=VTOY_I386   cpio=cpio_x86   lz4=lz4cat     zstd=zstdcat ;;
    aa64) arch=VTOY_AA64   cpio=cpio_arm64 lz4=lz4cataa64 zstd=zstdcataa64 ;;
    m64e) arch=VTOY_MIPS64 cpio=cpio_mips64 lz4=lz4catm64e ;;
    *) echo "unknown word size $bits" >&2; exit 1 ;;
esac
CC='musl-gcc -static -Os -s -D_FILE_OFFSET_BITS=64'
bb=$OUT/IMG/$cpio/ventoy/busybox
tool=$OUT/IMG/$cpio/ventoy/tool
mkdir -p "$bb" "$tool" "$OUT/VtoyTool/vtoytool/00"

# vtchmod: makes the unpacked busybox executable.
$CC /src/BUSYBOX/chmod/vtchmod.c -o "$bb/vtchmod$bits"

# xzminidec: XZ Embedded 20130513 with Ventoy's integer casts.
cp -r /src/Ventoy2Disk/Ventoy2Disk/xz-embedded-20130513 xz
make -C xz/userspace -f ventoy_makefile64_musl CC="$CC -std=gnu89" CFLAGS= xzminidec
cp xz/userspace/xzminidec "$bb/xzminidec$bits"
if [ "$bits" = 64 ]; then
    # Upstream had a second copy, for systems where the dietlibc one failed.
    cp "$bb/xzminidec64" "$bb/xzminidec64_musl"
    cp "$bb/vtchmod64" "$bb/vtchmod64_musl"
fi

# smallz4cat.c is identical to https://create.stephan-brumme.com/smallz4/smallz4cat.c
$CC /src/LZIP/smallz4cat.c -o "$tool/$lz4"

# vtoytool. USE_DIET_C makes it use the C library's integer types, as musl needs.
cp -r /src/VtoyTool .
(cd VtoyTool && $CC -D$arch -DUSE_DIET_C -Wall -DBUILD_VTOY_TOOL ./*.c BabyISO/*.c -IBabyISO -o "$OUT/VtoyTool/vtoytool/00/vtoytool_$bits")

# Ventoy does not use the rest on MIPS64.
if [ "$bits" = m64e ]; then return; fi

# vblade
cp -r /src/VBLADE/vblade-master vblade
mkdir -p "$OUT/VBLADE/vblade-master" "$OUT/LZIP" "$OUT/ZSTD"
(cd vblade && $CC linux.c aoe.c ata.c bpf.c -o "$OUT/VBLADE/vblade-master/vblade_$bits")

# lunzip 1.11, identical to the official archive
tar xf /src/LZIP/lunzip-1.11.tar.gz
(cd lunzip-1.11 && ./configure CC=musl-gcc CFLAGS='-Os' LDFLAGS='-static -s' && make)
cp lunzip-1.11/lunzip "$OUT/LZIP/lunzip$bits"

# zstdcat: the official decoder in one file, with Ventoy's small main program
tar xf /dl/zstd-1.6.0.tar.gz
(
    cd zstd-1.6.0/build/single_file_libs
    python3 combine.py -r ../../lib -x legacy/zstd_legacy.h -o zstddeclib.c zstddeclib-in.c
    cp /src/ZSTD/mini_zstdcat.c examples/
    $CC -std=c99 examples/mini_zstdcat.c -o "$OUT/ZSTD/$zstd"
)

# Usage: unsquashfs.sh 64|32|aa64
# squashfs-tools 4.4 with Ventoy's changes, and the official archives of the
# libraries it uses. Upstream keeps edited copies of two of them. LZO 2.10 has
# the GCC 6 fix that upstream added to 2.08.
bits=$1
case $bits in 64) machine=x86_64 ;; 32) machine=i686 ;; aa64) machine=aarch64 ;; esac
S=$PWD/SQUASHFS
mkdir -p "$S/LIB" "$OUT/SQUASHFS"
cp -r /src/SQUASHFS/. "$S/"
mkdir -p "$S/SRC"
cd "$S/SRC"
export CC=musl-gcc
host=$machine-linux-gnu

tar xf /dl/lz4-1.8.1.2.tar.gz
make -C lz4-1.8.1.2/lib install PREFIX="$S/LIB/LZ4" BUILD_SHARED=no

tar xf /dl/xz-5.0.4.tar.gz
(cd xz-5.0.4 && ./configure --build=$host --prefix="$S/LIB/LZMA" --disable-xz --disable-xzdec \
    --disable-lzmadec --disable-lzmainfo --disable-shared --enable-small && make && make install)

tar xf /dl/lzo-2.10.tar.gz
(cd lzo-2.10 && ./configure --build=$host --prefix="$S/LIB/LZO" --disable-shared && make && make install)

tar xf /dl/zstd-1.4.4.tar.gz
make -C zstd-1.4.4/lib libzstd.a ZSTD_LIB_COMPRESSION=0
mkdir -p "$S/LIB/ZSTD/lib" "$S/LIB/ZSTD/include"
cp zstd-1.4.4/lib/libzstd.a "$S/LIB/ZSTD/lib/"
cp zstd-1.4.4/lib/zstd.h zstd-1.4.4/lib/common/zstd_errors.h "$S/LIB/ZSTD/include/"

tar xf /dl/zlib-1.3.1.tar.gz
(cd zlib-1.3.1 && ./configure --static --prefix="$S/LIB/ZLIB" && make && make install)

cd "$S/squashfs-tools-4.4/squashfs-tools"
# musl has these types already, with another spelling on x86_64.
sed -i '/^typedef unsigned long long uint64_t;/d; /^typedef unsigned int    uint32_t;/d' unsquashfs.c
make unsquashfs LZMA_LIBDIR="$S/LIB/LZMA" LZ4_LIBDIR="$S/LIB/LZ4" ZSTD_LIBDIR="$S/LIB/ZSTD" \
    LZO_LIBDIR="$S/LIB/LZO" VTZLIB="$S/LIB/ZLIB/lib/libz.a" \
    EXTRA_CFLAGS="-I$S/LIB/ZLIB/include" LDFLAGS=-static
strip --strip-all -o "$OUT/SQUASHFS/unsquashfs_$bits" unsquashfs

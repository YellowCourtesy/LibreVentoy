# Usage: fuseiso.sh 64|32|aa64
# vtoy_fuse_iso with libfuse 2.9.9, the version named in FUSEISO/build_libfuse.sh.
bits=$1
case $bits in 64) machine=x86_64 ;; 32) machine=i686 ;; aa64) machine=aarch64 ;; esac
tar xf /dl/fuse-2.9.9.tar.gz
(
    cd fuse-2.9.9
    ./configure --build=$machine-linux-gnu \
        --prefix=/build/LIBFUSE --disable-example --disable-util --disable-shared --enable-static CC=musl-gcc
    make -j"$(nproc)"
    make install
)
mkdir -p "$OUT/FUSEISO"
musl-gcc -static -s -O2 -D_FILE_OFFSET_BITS=64 -ILIBFUSE/include \
    /src/FUSEISO/vtoy_fuse_iso.c LIBFUSE/lib/libfuse.a -o "$OUT/FUSEISO/vtoy_fuse_iso_$bits"

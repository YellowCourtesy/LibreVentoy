# Usage: exfat.sh 64|32|aa64|m64e
# mkexfatfs and mount.exfat-fuse from relan/exfat 1.3.0, the version named in
# ExFAT/buidexfat.sh, with libfuse 2.9.9.
bits=$1
case $bits in
    64)   host=x86_64-linux-gnu  inst=x86_64 ;;
    32)   host=i686-linux-gnu    inst=i386 ;;
    aa64) host=aarch64-linux-gnu inst=aarch64 ;;
    m64e) host=mips64el-linux-gnu inst=mips64el ;;
    *) echo "unknown machine $bits" >&2; exit 1 ;;
esac
inst=$OUT/INSTALL/tool/$inst
mkdir -p "$inst"

tar xf /dl/exfat-utils-1.3.0.tar.gz
(
    cd exfat-utils-1.3.0
    ./configure --build=$host CC=musl-gcc CFLAGS='-O2 -D_FILE_OFFSET_BITS=64' LDFLAGS=-static
    make -j"$(nproc)"
)
strip --strip-all -o "$inst/mkexfatfs" exfat-utils-1.3.0/mkfs/mkexfatfs

tar xf /dl/fuse-2.9.9.tar.gz
(
    cd fuse-2.9.9
    ./configure --build=$host --prefix=/build/LIBFUSE --disable-example --disable-util \
        --disable-shared --enable-static CC=musl-gcc
    make -j"$(nproc)"
    make install
)
tar xf /dl/fuse-exfat-1.3.0.tar.gz
(
    cd fuse-exfat-1.3.0
    # Ventoy's one change, from ExFAT/buidexfat.sh: a name that starts with @
    # keeps systemd from killing the program when it leaves the initramfs.
    sed -i "/printf.*VERSION/a\    if (access(\"/etc/initrd-release\", F_OK) >= 0) argv[0][0] = '@';" fuse/main.c
    grep -q "argv\[0\]\[0\] = '@'" fuse/main.c
    ./configure --build=$host CC=musl-gcc CFLAGS='-O2 -D_FILE_OFFSET_BITS=64' LDFLAGS=-static \
        FUSE_CFLAGS="-I/build/LIBFUSE/include" FUSE_LIBS="/build/LIBFUSE/lib/libfuse.a -pthread"
    make -j"$(nproc)"
)
strip --strip-all -o "$inst/mount.exfat-fuse" fuse-exfat-1.3.0/fuse/mount.exfat-fuse

# Usage: veritysetup.sh 64|32
# cryptsetup 1.7.5. The only tool here that uses glibc and Debian's static
# libraries (libgcrypt, popt, uuid), linked in completely. Debian has no static
# libdevmapper, so that one is built here, from the source dmsetup.sh uses.
bits=$1
build=$([ "$bits" = 64 ] && echo x86_64 || echo i686)-linux-gnu
tar xf /dl/device-mapper.1.02.28.tgz
(
    cd device-mapper.1.02.28
    ./configure --build=$build --prefix=/build/dm --disable-nls --disable-selinux --enable-static_link
    make -C include && make -C lib
    mkdir -p /build/dm
    cp lib/ioctl/libdevmapper.a lib/libdevmapper.h /build/dm/
)
tar xf /dl/cryptsetup-1.7.5.tar.xz
cd cryptsetup-1.7.5
./configure --build=$build CPPFLAGS=-I/build/dm LDFLAGS=-L/build/dm \
    --enable-static --enable-static-cryptsetup --disable-shared --disable-nls --disable-udev --disable-selinux
make -j"$(nproc)"
mkdir -p "$OUT/cryptsetup"
strip --strip-all -o "$OUT/cryptsetup/veritysetup$bits" src/veritysetup.static

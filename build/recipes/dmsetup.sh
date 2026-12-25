# Usage: dmsetup.sh 64|32
# device-mapper 1.02.28. Upstream used CentOS 5's package of the same version,
# this is the original archive. An old version on purpose, for old kernels.
bits=$1
tar xf /dl/device-mapper.1.02.28.tgz
cd device-mapper.1.02.28
# Its config.guess is too old to look at the machine, so name it.
./configure --build=$([ "$bits" = 64 ] && echo x86_64 || echo i686)-linux-gnu \
    --disable-nls --disable-selinux --disable-shared --enable-static_link CC=musl-gcc
# Both changes are from DMSETUP/build.txt. rpl_malloc is a function that
# configure expects the program to bring along when it can't run its test.
sed -i '/#define malloc rpl_malloc/d' include/configure.h
make
mkdir -p "$OUT/DMSETUP"
strip --strip-all -o "$OUT/DMSETUP/dmsetup$bits" dmsetup/dmsetup.static

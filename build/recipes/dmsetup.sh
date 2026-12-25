# Usage: dmsetup.sh 64|32|aa64|m64e
# device-mapper 1.02.28. Upstream used CentOS 5's package of the same version,
# this is the original archive. An old version on purpose, for old kernels.
bits=$1
case $bits in 64) machine=x86_64 ;; 32) machine=i686 ;; aa64) machine=aarch64 ;; m64e) machine=mips64el ;; esac
tar xf /dl/device-mapper.1.02.28.tgz
cd device-mapper.1.02.28
# Its config.guess is too old to look at the machine, so name it. ARM64 and
# this kind of MIPS64 are newer than both files, so use Debian's.
if [ "$bits" = aa64 ] || [ "$bits" = m64e ]; then cp /usr/share/misc/config.{guess,sub} autoconf/; fi
./configure --build=$machine-linux-gnu \
    --disable-nls --disable-selinux --disable-shared --enable-static_link CC=musl-gcc
# Both changes are from DMSETUP/build.txt. rpl_malloc is a function that
# configure expects the program to bring along when it can't run its test.
sed -i '/#define malloc rpl_malloc/d' include/configure.h
make
mkdir -p "$OUT/DMSETUP"
strip --strip-all -o "$OUT/DMSETUP/dmsetup$bits" dmsetup/dmsetup.static

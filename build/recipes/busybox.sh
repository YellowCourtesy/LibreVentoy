# Usage: busybox.sh 64|32|aa64|m64e
# BusyBox 1.32.0, the version named in BUSYBOX/build.txt: one full program, and
# the single commands that are needed before the full one is unpacked.
bits=$1
case $bits in
    64)   cpio=cpio_x86   inst=x86_64  ;;
    32)   cpio=cpio_x86   inst=i386    ;;
    aa64) cpio=cpio_arm64 inst=aarch64 ;;
    m64e) cpio=cpio_mips64 inst=mips64el ;;
    *) echo "unknown machine $bits" >&2; exit 1 ;;
esac
bb=$OUT/IMG/$cpio/ventoy/busybox
tool=$OUT/IMG/$cpio/ventoy/tool
inst=$OUT/INSTALL/tool/$inst
mkdir -p "$bb" "$inst"
tar xf /dl/busybox-1.32.0.tar.bz2

# build NAME: compile the configuration in NAME/.config
build() {
    # BusyBox stores its build time unless this is set.
    export KCONFIG_NOTIMESTAMP=1
    (yes '' || true) | make -C busybox-1.32.0 O="$PWD/$1" oldconfig > /dev/null
    make -C "$1" -j"$(nproc)" CC=musl-gcc HOSTCC=gcc busybox
}

# single NAME OPTION...: a program with only these commands
single() {
    local name=$1; shift
    mkdir "$name"
    make -C busybox-1.32.0 O="$PWD/$name" allnoconfig > /dev/null
    for o in STATIC LFS "$@"; do
        sed -i "s/^# CONFIG_$o is not set\$/CONFIG_$o=y/" "$name/.config"
        grep -q "^CONFIG_$o=y\$" "$name/.config"
    done
    build "$name"
}

# The full program: the default configuration, linked statically.
mkdir full
make -C busybox-1.32.0 O="$PWD/full" defconfig > /dev/null
sed -i 's/^# CONFIG_STATIC is not set$/CONFIG_STATIC=y/' full/.config
grep -q '^CONFIG_STATIC=y$' full/.config
build full
xz --check=crc32 -c full/busybox > "$bb/busybox$bits.xz"

# Ventoy's own configurations. The x86_64 ones name no compiler options, so they
# also serve for i386.
case $bits in aa64) conf=aarch64 ;; m64e) conf=mips64el ;; *) conf=x86_64 ;; esac
for n in ash xzcat hexdump; do
    mkdir "$n"
    # musl's off_t is always 64 bits, also on i386, so LFS has to be on.
    sed 's/^# CONFIG_LFS is not set$/CONFIG_LFS=y/' "/src/BUSYBOX/${conf}_$n.config" > "$n/.config"
    grep -q '^CONFIG_LFS=y$' "$n/.config"
    # The ARM64 and MIPS64 ones name upstream's compiler. This one is chosen in build().
    sed -i 's/^CONFIG_CROSS_COMPILER_PREFIX=.*/CONFIG_CROSS_COMPILER_PREFIX=""/' "$n/.config"
    build "$n"
    cp "$n/busybox" "$inst/$n"
done
if [ "$bits" = 64 ]; then
    cp ash/busybox "$bb/64h"
elif [ "$bits" = aa64 ]; then
    cp ash/busybox "$bb/a64"
elif [ "$bits" = m64e ]; then
    cp ash/busybox "$bb/m64"
else
    mkdir -p "$tool"
    cp ash/busybox "$bb/ash"
    # ar and inotifyd exist only as 32-bit programs in Ventoy.
    single ar AR FEATURE_AR_LONG_FILENAMES FEATURE_AR_CREATE
    single inotifyd INOTIFYD
    cp ar/busybox "$tool/ar"
    cp inotifyd/busybox "$tool/inotifyd"
fi
if [ "$bits" = 64 ] || [ "$bits" = 32 ]; then
    xz --check=crc32 -c xzcat/busybox > "$bb/xzcat${bits}_musl.xz"
fi

# Usage: busybox.sh 64|32
# BusyBox 1.32.0, the version named in BUSYBOX/build.txt: one full program, and
# the single commands that are needed before the full one is unpacked.
bits=$1
bb=$OUT/IMG/cpio_x86/ventoy/busybox
tool=$OUT/IMG/cpio_x86/ventoy/tool
if [ "$bits" = 64 ]; then inst=$OUT/INSTALL/tool/x86_64; else inst=$OUT/INSTALL/tool/i386; fi
mkdir -p "$bb" "$tool" "$inst"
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

# Ventoy's own configurations. They are for x86_64 but name no compiler options.
for n in ash xzcat hexdump; do
    mkdir "$n"
    # musl's off_t is always 64 bits, also on i386, so LFS has to be on.
    sed 's/^# CONFIG_LFS is not set$/CONFIG_LFS=y/' "/src/BUSYBOX/x86_64_$n.config" > "$n/.config"
    grep -q '^CONFIG_LFS=y$' "$n/.config"
    build "$n"
    cp "$n/busybox" "$inst/$n"
done
if [ "$bits" = 64 ]; then
    cp ash/busybox "$bb/64h"
else
    cp ash/busybox "$bb/ash"
    # ar and inotifyd exist only as 32-bit programs in Ventoy.
    single ar AR FEATURE_AR_LONG_FILENAMES FEATURE_AR_CREATE
    single inotifyd INOTIFYD
    cp ar/busybox "$tool/ar"
    cp inotifyd/busybox "$tool/inotifyd"
fi
xz --check=crc32 -c xzcat/busybox > "$bb/xzcat${bits}_musl.xz"

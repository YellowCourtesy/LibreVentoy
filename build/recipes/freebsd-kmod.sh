# geom_ventoy.ko, the kernel module that shows a FreeBSD kernel the ISO on the
# stick as a disk. Compiled for every FreeBSD series Ventoy supports.
#
# A module works on all later releases of its series, so each one is compiled
# against the kernel headers of an early release. These are the releases that
# upstream used, according to the version stored in its modules.
#   /dl/freebsd-src-9.3.txz /dl/freebsd-src-10.0.txz /dl/freebsd-src-11.0.txz
#   /dl/freebsd-src-12.0.txz /dl/freebsd-src-13.0.txz /dl/freebsd-src-14.0.txz
#   /dl/freebsd-src-15.0.txz
# MidnightBSD comes from FreeBSD and uses the same code. Upstream has modules
# for its versions 1 and 2. Versions 3 and 4 are new here.
#   /dl/midnightbsd-src-1.2.txz /dl/midnightbsd-src-2.0.txz
#   /dl/midnightbsd-src-3.0.0.txz /dl/midnightbsd-src-4.0.txz
code=/src/Unix/ventoy_unix_src/FreeBSD/geom_ventoy_src
ko=$OUT/Unix/ventoy_unix
dl=/dl

# kmod HEADERS CODE amd64|i386 OUTPUT
# Compiler and linker options from sys/conf/kmod.mk, kern.mk and config.mk.
kmod() {
    local sys=$1 src=$2 machine=$3 out=$4 work script= flags
    work=$(mktemp -d)
    mkdir -p "$(dirname "$out")"
    flags='-O2 -fno-strict-aliasing -D_KERNEL -DKLD_MODULE -nostdinc -fno-common -ffreestanding -fwrapv
        -fstack-protector -std=gnu99 -msoft-float -mno-mmx -mno-sse -mno-aes -mno-avx -fno-asynchronous-unwind-tables'
    ln -s "$sys/$machine/include" "$work/machine"
    [ ! -d "$sys/x86/include" ] || ln -s "$sys/x86/include" "$work/x86"
    if [ "$machine" = amd64 ]; then
        flags="$flags --target=x86_64-unknown-freebsd -mcmodel=kernel -mno-red-zone
            -fno-omit-frame-pointer -mno-omit-leaf-frame-pointer"
        ln -s "$sys/i386/include" "$work/i386"
    else
        flags="$flags --target=i686-unknown-freebsd -march=i686 -fPIC"
    fi
    {
        echo '#define SMP 1'
        echo '#define MAC 1'
        echo '#define VIMAGE 1'
        awk '$1 == "options" && $2 !~ "GEOM_" { print "#define", $2, "1" }' "$sys/$machine/conf/DEFAULTS"
    } > "$work/opt_global.h"
    (
        cd "$work"
        mkdir -p geom/ventoy
        cp "$src"/geom/ventoy/g_ventoy.[ch] geom/ventoy/
        # shellcheck disable=SC2086
        clang-13 $flags -include opt_global.h -I. -I"$sys" -I"$sys/contrib/ck/include" \
            -c geom/ventoy/g_ventoy.c -o g_ventoy.o
        if [ -e "$sys/conf/ldscript.kmod.$machine" ]; then script="-T $sys/conf/ldscript.kmod.$machine"; fi
        if [ "$machine" = amd64 ]; then
            # shellcheck disable=SC2086
            ld.lld-13 -m elf_x86_64_fbsd -d -warn-common $script -r -o geom_ventoy.ko g_ventoy.o
        else
            # shellcheck disable=SC2086
            ld.lld-13 -m elf_i386_fbsd -d -warn-common $script -r -o geom_ventoy.kld g_ventoy.o
            ld.lld-13 -m elf_i386_fbsd -Bshareable -znotext -znorelro -d -warn-common -o geom_ventoy.ko geom_ventoy.kld
        fi
        llvm-objcopy-13 --strip-debug geom_ventoy.ko
        xz --check=crc32 -c geom_ventoy.ko > "$out"
    )
}

for release in 9.3 10.0 11.0 12.0 13.0 14.0 15.0; do
    mkdir "$release"
    tar xJf "$dl/freebsd-src-$release.txz" -C "$release" usr/src/sys
    sys=$PWD/$release/usr/src/sys
    series=${release%%.*}.x
    kmod "$sys" "$code/$series/sys" amd64 "$ko/FreeBSD/geom_ventoy_ko/$series/64/geom_ventoy.ko.xz"
    # FreeBSD 15 no longer exists for 32-bit PCs.
    if [ "$series" != 15.x ]; then
        kmod "$sys" "$code/$series/sys" i386 "$ko/FreeBSD/geom_ventoy_ko/$series/32/geom_ventoy.ko.xz"
    fi
    # Two systems are based on a development version from before the release.
    # As Unix/FreeBsdKernelVerMagic.txt describes, the same code is compiled
    # with their version number, which is the one in upstream's modules.
    case $series in
        13.x) name=ClonOS number=1300047 ;;
        14.x) name=pfSense number=1400085 ;;
        *) name= ;;
    esac
    if [ -n "$name" ]; then
        sed -i "s/^\(#define __FreeBSD_version\) [0-9]*/\1 $number/" "$sys/sys/param.h"
        kmod "$sys" "$code/$series/sys" amd64 "$ko/$name/geom_ventoy_ko/$series/64/geom_ventoy.ko.xz"
    fi
    rm -r "$release"
done

# Release, the FreeBSD series whose code fits, folder that grub.cfg looks in.
# Version 1 is in 11.x, as upstream.
while read -r release series folder; do
    mkdir "$release"
    tar xJf "$dl/midnightbsd-src-$release.txz" -C "$release" usr/src/sys
    sys=$PWD/$release/usr/src/sys
    kmod "$sys" "$code/$series/sys" amd64 "$ko/MidnightBSD/geom_ventoy_ko/$folder/64/geom_ventoy.ko.xz"
    kmod "$sys" "$code/$series/sys" i386 "$ko/MidnightBSD/geom_ventoy_ko/$folder/32/geom_ventoy.ko.xz"
    rm -r "$release"
done <<EOF
1.2 11.x 11.x
2.0 11.x 2.x
3.0.0 12.x 3.x
4.0 13.x 4.x
EOF

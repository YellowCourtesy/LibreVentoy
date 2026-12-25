# dm-mod.ko for small distributions whose boot files lack the device mapper,
# which Ventoy needs to show the ISO as a disk. A module only works on exactly
# one kernel, so each one is compiled from the kernel version and configuration
# of that release. Other changes the distributions make are not included.
dl=/dl
configs=/src/build/kernel-configs

# dm_module FOLDER RELEASE CONFIG: the kernel source is in the current folder.
# RELEASE is what "uname -r" prints, and "builtin" is 1 if the distribution's
# kernel already contains dm-builtin.c.
dm_module() {
    local out=$OUT/IMG/vtloopex/$1/vtloopex/dm-mod/$2/64 release=$2 builtin=1 folders=drivers/md f
    local flags=-fno-pie
    cp "$3" .config
    grep -q '^CONFIG_BLK_DEV_DM_BUILTIN=y' .config || builtin=0
    if grep -q '^CONFIG_DAX=m' .config; then folders='drivers/dax drivers/md'; fi
    # The kernel then keeps three more values for each module, so the module has
    # to leave room for them (struct mod_arch_specific in asm/module.h).
    if grep -q '^CONFIG_UNWINDER_ORC=y' .config; then flags+=' -DCONFIG_UNWINDER_ORC=1'; fi
    # The last three only matter for the kernel itself, and need libraries that
    # are not in the build environment.
    scripts/config -e MD -m BLK_DEV_DM -d SYSTEM_TRUSTED_KEYRING -d STACK_VALIDATION -d UNWINDER_ORC \
        -e UNWINDER_FRAME_POINTER
    # Without a line in the file, "make olddefconfig" would turn this on, and the
    # module would need a function the kernel does not have (Dragora).
    grep -Eq '^CONFIG_(CC_)?STACKPROTECTOR=y' .config || scripts/config -d STACKPROTECTOR
    make olddefconfig
    sed -i '/extract-cert/d' scripts/Makefile
    if [ "$builtin" = 0 ]; then
        sed -i -e '/BLK_DEV_DM_BUILTIN/d' -e '0,/^dm-mod-y\s*+= /s//&dm-builtin.o /' drivers/md/Makefile
    fi
    # Debian's compiler makes position-independent programs by default. Old
    # kernels do not turn that off themselves.
    make -j"$(nproc)" KCFLAGS="$flags" modules_prepare
    [ "$(cat include/config/kernel.release)" = "$release" ] || { echo "not $release" >&2; exit 1; }
    mkdir -p "$out"
    for f in $folders; do
        make -j"$(nproc)" KCFLAGS="$flags" "M=$f" modules
    done
    for f in drivers/dax/dax.ko drivers/md/dm-mod.ko; do
        [ -e "$f" ] || continue
        strip --strip-debug "$f"
        python3 /src/build/plt32-to-pc32.py "$f"
        xz --check=crc32 -c "$f" > "$out/$(basename "$f").xz"
    done
}

# source VERSION: unpack a kernel in a folder that always has the same name
kernel() { rm -rf linux; mkdir linux; tar xJf "$dl/linux-$1.tar.xz" -C linux --strip-components=1; }

# LibreELEC 10.0.1 and 9.2.0:
#   /dl/linux-5.10.76.tar.xz /dl/libreelec-10.0.1.conf
#   /dl/linux-5.1.16.tar.xz /dl/libreelec-9.2.0.conf
kernel 5.10.76; (cd linux; dm_module LibreELEC 5.10.76 $dl/libreelec-10.0.1.conf)
kernel 5.1.16; (cd linux; dm_module LibreELEC 5.1.16 $dl/libreelec-9.2.0.conf)

# Lakka 3.1, and 2.1 to 2.3.2 with the real-time patch:
#   /dl/linux-5.10.35.tar.xz /dl/lakka-3.1.conf
#   /dl/linux-4.11.12.tar.xz /dl/patch-4.11.12-rt14.patch.xz /dl/lakka-2.3.2.conf
kernel 5.10.35; (cd linux; dm_module lakka 5.10.35 $dl/lakka-3.1.conf)
kernel 4.11.12
(cd linux; xz -dc $dl/patch-4.11.12-rt14.patch.xz | patch -p1; dm_module lakka 4.11.12-rt14 $dl/lakka-2.3.2.conf)

# CRUX 3.5: /dl/linux-4.19.48.tar.xz
kernel 4.19.48; (cd linux; dm_module crux 4.19.48 $configs/crux-3.5.config)

# Dragora 3.0 beta 1: /dl/linux-4.19.79.tar.xz
# Its kernel is Linux-libre, which only leaves out firmware and drivers.
kernel 4.19.79; (cd linux; echo -gnu > localversion; dm_module dragora 4.19.79-gnu $configs/dragora-3.0-beta1.config)

# Vine Linux 6.5: /dl/linux-4.4.52.tar.xz
# This kernel also compares a checksum of every function the module uses.
kernel 4.4.52
(cd linux; echo -2vl6 > localversion; cp $configs/vine-6.5.symvers Module.symvers; dm_module vine 4.4.52-2vl6 $configs/vine-6.5.config)

# dragonfly.mfs.xz, the small start disk for DragonFly BSD ISOs. It finds the
# ISO on the stick and hands over to the system on it. Upstream makes it on a
# DragonFly computer with Unix/ventoy_unix_src/DragonFly/build.sh and
# Unix/ventoy_unix/DragonFly/mkinitrd.sh. Here Clang compiles it on Linux.
#   /dl/dfly-x86_64-6.4.2_REL.iso  headers, libc and the other system libraries
#   /dl/dragonfly-6.4.2.tar.gz     source of dmsetup and libdevmapper
system=$PWD/system
mkdir "$system"
bsdtar -xf /dl/dfly-x86_64-6.4.2_REL.iso -C "$system" usr/include usr/lib/{libc,libutil,libprop,libkiconv}.a \
    usr/lib/crt{1,i,n}.o usr/lib/gcc80/{crtbegin.o,crtend.o,libgcc.a,libgcc_eh.a}
tar xzf /dl/dragonfly-6.4.2.tar.gz DragonFlyBSD-6.4.2/{contrib/lvm2,sys/dev/disk/dm}
lvm=$PWD/DragonFlyBSD-6.4.2/contrib/lvm2/dist

# program OUTPUT OPTIONS_AND_FILES...: compile and link a static program.
program() {
    local out=$PWD/$1 lib=$system/usr/lib; shift
    mkdir "$out.o"
    (cd "$out.o" && clang-13 --target=x86_64-unknown-dragonfly -nostdinc -isystem "$system/usr/include" \
        -Os -fno-stack-protector -Wno-everything -c "$@")
    ld.lld-13 -m elf_x86_64 -static --strip-all -o "$out" "$lib/crt1.o" "$lib/crti.o" "$lib/gcc80/crtbegin.o" \
        "$out.o"/*.o "-L$lib" "-L$lib/gcc80" --start-group -lutil -lkiconv -lprop -lc -lgcc -lgcc_eh --end-group \
        "$lib/gcc80/crtend.o" "$lib/crtn.o"
}

mkdir -p disk/sbin disk/dev disk/new_root disk/tmp
code=/src/Unix/ventoy_unix_src/DragonFly
program disk/sbin/init -DMOUNT_NOMAIN "-I$code" "$code"/*.c
# Files and options from gnu/lib/libdevmapper/Makefile and gnu/sbin/dmsetup/Makefile
program disk/sbin/dmsetup -D__LIB_DEVMAPPER__ -DDM_DEVICE_UID=0 -DDM_DEVICE_GID=0 -DDM_DEVICE_MODE=0600 \
    -I"$lvm"/{libdm,libdm/misc,libdm/mm,libdm/datastruct,libdm/ioctl,include} -I"$lvm/../../../sys/dev/disk/dm" \
    "$lvm"/libdm/datastruct/{bitset,hash,list}.c "$lvm"/libdm/libdm-{common,file,deptree,string,report}.c \
    "$lvm"/libdm/mm/{dbg_malloc,pool}.c "$lvm"/libdm/regex/{matcher,parse_rx,ttree}.c \
    "$lvm"/libdm/ioctl/{libdm-dragonfly-iface,libdm_dragonfly}.c "$lvm/tools/dmsetup.c"
rm -r disk/sbin/*.o
chmod -R 755 disk

# GRUB writes the position of the ISO between the two marks in dmtable.
mark=/src/Unix/ventoy_unix/DragonFly/dmtable
{ cat $mark; head -c 8M /dev/zero; cat $mark; } > disk/dmtable
# makefs takes the files in the order the folder lists them. On a disk that is
# different on every computer. In memory it follows the order they were made in.
ready=/dev/shm/disk
mkdir "$ready"
tar -C disk --sort=name -c . | tar -C "$ready" -x
find "$ready" -exec touch -h -d "@$SOURCE_DATE_EPOCH" {} +
# Same layout as "newfs -i 131072 -m 0" on 12 MB makes.
makefs -t ffs -B little -T "$SOURCE_DATE_EPOCH" -s 12m \
    -o version=1,bsize=16384,fsize=2048,density=131072,minfree=0,optimization=space dragonfly.mfs "$ready"
# makefs leaves two of its own memory addresses in both copies of the superblock
# (fs_contigdirs and fs_csp in ffs/fs.h). The kernel replaces them when it mounts.
for position in $((0x2340)) $((0x4340)); do
    head -c 16 /dev/zero | dd of=dragonfly.mfs bs=1 seek="$position" conv=notrunc status=none
done
mkdir -p "$OUT/INSTALL/ventoy"
xz --check=crc32 -c dragonfly.mfs > "$OUT/INSTALL/ventoy/dragonfly.mfs.xz"

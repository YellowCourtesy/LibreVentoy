# Usage: grub.sh x86_64-efi|i386-efi|i386-pc|arm64-efi|mips64el-efi
# GRUB 2.04 from GNU, with Ventoy's changed files from GRUB2/MOD_SRC on top.
platform=$1
case $platform in
    x86_64-efi) conf="--with-platform=efi";                 arg=uefi ;;
    i386-efi)   conf="--target=i386 --with-platform=efi";   arg=i386efi ;;
    i386-pc)    conf="--target=i386 --with-platform=pc";    arg= ;;
    # From GRUB2/buildgrub.sh.
    arm64-efi)  conf="--target=aarch64-linux-gnu --with-platform=efi"; arg=arm64 ;;
    # Debian's name for the target. Its compiler uses the 64-bit ABI by default,
    # and position-independent code, which does not fit GRUB's -mno-abicalls.
    mips64el-efi) conf="--target=mips64el-linux-gnuabi64 --with-platform=efi"; arg=mips64el
        export TARGET_CC='mips64el-linux-gnuabi64-gcc -fno-pie -no-pie' ;;
    *) echo "unknown platform $platform" >&2; exit 1 ;;
esac

mkdir -p GRUB2/SRC GRUB2/NBP INSTALL/EFI/BOOT INSTALL/grub
tar -xf /dl/grub-2.04.tar.xz -C GRUB2/SRC
cp -a /src/GRUB2/MOD_SRC/grub-2.04 GRUB2/SRC/
# The menu checks an ISO with the same code as the installers, see ventoy_isocheck.c.
cp /src/StickCheck/{stickcheck.h,isocheck.h,isocheck.c} GRUB2/SRC/grub-2.04/grub-core/ventoy/
top=$PWD
cd GRUB2/SRC/grub-2.04
./autogen.sh
# Ventoy's miniz.c has indentation that GCC 8 reports as an error.
./configure $conf --prefix="$top/GRUB2/INSTALL/" --disable-werror
make -j"$(nproc)"
bash install.sh $arg
cd "$top"

cp -a INSTALL "$OUT/"
if [ "$platform" = i386-pc ]; then
    # The packaging script runs this one on the build machine.
    install -D GRUB2/INSTALL/sbin/grub-bios-setup "$OUT/host/grub-bios-setup"
fi

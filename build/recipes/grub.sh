# Usage: grub.sh x86_64-efi|i386-efi|i386-pc|arm64-efi
# GRUB 2.04 from GNU, with Ventoy's changed files from GRUB2/MOD_SRC on top.
platform=$1
case $platform in
    x86_64-efi) conf="--with-platform=efi";                 arg=uefi ;;
    i386-efi)   conf="--target=i386 --with-platform=efi";   arg=i386efi ;;
    i386-pc)    conf="--target=i386 --with-platform=pc";    arg= ;;
    # From GRUB2/buildgrub.sh.
    arm64-efi)  conf="--target=aarch64-linux-gnu --with-platform=efi"; arg=arm64 ;;
    *) echo "unknown platform $platform" >&2; exit 1 ;;
esac

mkdir -p GRUB2/SRC GRUB2/NBP INSTALL/EFI/BOOT INSTALL/grub
tar -xf /dl/grub-2.04.tar.xz -C GRUB2/SRC
cp -a /src/GRUB2/MOD_SRC/grub-2.04 GRUB2/SRC/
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

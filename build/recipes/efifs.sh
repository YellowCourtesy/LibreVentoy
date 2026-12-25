# Usage: efifs.sh x64|ia32|aa64
# EfiFs, the UEFI drivers for ISO 9660 and UDF, with Ventoy's three changed
# files from EDK2/efiffs/mod. The unchanged copies in EDK2/efiffs/org are
# identical to EfiFs commit 6e00f7e, the last one before those files changed.
# grub-4dd4ceec is the GRUB commit which that EfiFs commit names as submodule.
postfix=$1
case $postfix in
    x64)  arch=X64 ;;
    ia32) arch=IA32 ;;
    aa64) arch=AARCH64; export GCC48_AARCH64_PREFIX=aarch64-linux-gnu- ;;
    *) echo "unknown architecture $postfix" >&2; exit 1 ;;
esac

unzip -q /dl/edk2-stable201911.zip
cd edk2-edk2-stable201911
mkdir -p EfiFsPkg/grub
tar xf /dl/efifs-6e00f7e.tar.gz -C EfiFsPkg --strip-components=1
tar xf /dl/grub-4dd4ceec.tar.gz -C EfiFsPkg/grub --strip-components=1
# Steps from the EfiFs README, section "Commands to compile EfiFs using EDK2".
(cd EfiFsPkg/grub && patch -p1 < ../0000-GRUB-fixes.patch)

# Stop if Ventoy's "org" files are not what is being replaced here.
for f in src/file.c src/logging.c grub/grub-core/fs/iso9660.c; do
    cmp "/src/EDK2/efiffs/org/$f" "EfiFsPkg/$f"
done
cp -r /src/EDK2/efiffs/mod/. EfiFsPkg/

# Same change as in edk2.sh, and for the same reason.
sed -i '/^DEFINE GCC48_IA32_CC_FLAGS /s/ -m32 / -m32 -fno-pic -fno-pie /' BaseTools/Conf/tools_def.template
grep -q '^DEFINE GCC48_IA32_CC_FLAGS .* -fno-pic -fno-pie ' BaseTools/Conf/tools_def.template

export PYTHON_COMMAND=python3
make -j"$(nproc)" -C BaseTools
bash EfiFsPkg/set_grub_cpu.sh $arch
bash -c '. ./edksetup.sh && for m in Iso9660 Udf; do
    build -a '$arch' -b RELEASE -t GCC48 -p EfiFsPkg/EfiFsPkg.dsc -m EfiFsPkg/EfiFsPkg/$m.inf || exit 1
done'

mkdir -p "$OUT/INSTALL/ventoy"
for fs in iso9660 udf; do
    cp "Build/EfiFs/RELEASE_GCC48/$arch/$fs.efi" "$OUT/INSTALL/ventoy/${fs}_$postfix.efi"
done

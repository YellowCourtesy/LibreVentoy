# memdisk from Syslinux 6.03. Upstream ships the prebuilt copy in that archive,
# so the prebuilt files are deleted first.
tar -xf /dl/syslinux-6.03.tar.xz
cd syslinux-6.03
rm -rf bios efi32 efi64
mkdir bios
# The two files the full build would generate first (Makefile, version.gen and version.h rules).
perl version.pl version bios/version.gen '%define < @'
perl version.pl version bios/version.h '#define < @'
# Without HEXDATE the time of the build ends up in the file.
make bios memdisk HEXDATE="$(printf 0x%08x "$SOURCE_DATE_EPOCH")"
install -D -m 644 bios/memdisk/memdisk "$OUT/INSTALL/ventoy/memdisk"

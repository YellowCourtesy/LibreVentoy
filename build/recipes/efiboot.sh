# ventoy_efiboot.img: a small ISO with an empty place for a boot file, which
# GRUB fills in when it starts a .efi file. Options from EfiISO/mkefiiso.sh.
cp -r /src/EfiISO/ISO .
find ISO -exec touch -d "@$SOURCE_DATE_EPOCH" {} +
mkdir -p "$OUT/INSTALL/ventoy"
xorriso -as mkisofs -R -sysid VENTOY -V VENTOY -P "longpanda admin@ventoy.net" \
    -p 'https://www.ventoy.net' -o ventoy_efiboot.img ISO
xz --check=crc32 -c ventoy_efiboot.img > "$OUT/INSTALL/ventoy/ventoy_efiboot.img.xz"

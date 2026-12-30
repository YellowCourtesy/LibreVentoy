# Usage: fonts.sh
# The two fonts of the menu, from the glyphs in GNU Unifont, with GRUB's own
# program grub-mkfont. The character ranges of ascii.pf2 are the ones in GRUB's
# Makefile.am. GRUB2/MOD_SRC asks for the font by the name "Unknown
# Regular 16", the name upstream's files have.
tar -xf /dl/unifont-17.0.05.tar.gz
tar -xf /dl/grub-2.04.tar.xz
(cd grub-2.04 && ./configure --with-platform=efi --disable-werror && make -j"$(nproc)" -C grub-core/lib/gnulib && make -j"$(nproc)" grub-mkfont)

# From font/Makefile of Unifont, targets hex-stamp and bdf-stamp.
cd unifont-17.0.05/font
p=plane00
sort $p/unifont-base.hex $p/wqy.hex $p/hangul-syllables.hex $p/spaces.hex $p/plane00-unassigned.hex \
    $p/plane00-nonprinting.hex $p/custom00.hex > /build/unifont.hex
cd /build
perl unifont-17.0.05/src/hex2bdf --version 17.0.05 unifont.hex > unifont.bdf

fonts=$OUT/INSTALL/grub/fonts
mkdir -p "$fonts"
./grub-2.04/grub-mkfont -n Unknown -o "$fonts/unicode.pf2" unifont.bdf
./grub-2.04/grub-mkfont -n Unknown -r 0x0-0x7f,0x2190-0x2193,0x2501-0x251B -o "$fonts/ascii.pf2" unifont.bdf
xz --check=crc32 "$fonts"/*.pf2
for f in "$fonts"/*.xz; do mv "$f" "${f%.xz}"; done

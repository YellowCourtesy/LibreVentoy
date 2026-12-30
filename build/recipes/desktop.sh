# Usage: desktop.sh 64|32|aa64|m64e
# The installer as a desktop program, with GTK 2, GTK 3 or Qt 5, and VentoyGUI,
# which starts the one that fits the desktop. Same files and definitions as
# LinuxGUI/build_gtk.sh and build_qt.sh. Upstream has no GTK 2 one for ARM64
# and MIPS64.
case $1 in
    64) arch=x86_64 gtk='gtk2 gtk3' ;;
    32) arch=i386 gtk='gtk2 gtk3' ;;
    aa64) arch=aarch64 gtk=gtk3 ;;
    m64e) arch=mips64el gtk=gtk3 ;;
    *) echo "unknown machine $1" >&2; exit 1 ;;
esac
inst=$OUT/INSTALL/tool/$arch
mkdir -p "$inst"
S=/src/LinuxGUI/Ventoy2Disk
# File sizes are always 64-bit on 64-bit machines. Asking for that anyway makes
# Debian 10's glibc require version 2.28 instead of 2.17, and civetweb asks for
# it unless there is another value.
if [ "$1" = 32 ]; then bits=64; else bits=32; fi
flags="-O2 -Wall -DSTATIC=static -DINIT= -fPIC -D_FILE_OFFSET_BITS=$bits"
include="-I$S -I$S/Core -I$S/Web -I$S/Include -I$S/Lib/libhttp/include -I$S/Lib/fat_io_lib
    -I$S/Lib/xz-embedded/linux/include -I$S/Lib/xz-embedded/linux/include/linux -I$S/Lib/xz-embedded/userspace
    -I$S/Lib/exfat/src/libexfat -I$S/Lib/exfat/src/mkfs -I/src/StickCheck"

# The part that all of them share. Qt has its own stand-in for the web server.
mkdir common
# shellcheck disable=SC2086
for f in /src/StickCheck/{stickcheck,isocheck,isomount}.c "$S"/Core/*.c "$S"/Web/*.c "$S"/Lib/exfat/src/libexfat/*.c "$S"/Lib/exfat/src/mkfs/*.c \
         "$S"/Lib/fat_io_lib/*.c "$S/Lib/xz-embedded/linux/lib/decompress_unxz.c"; do
    gcc -std=gnu99 $flags -Wno-unused-function $include -c "$f" -o "common/$(basename "$f" .c).o"
done

# shellcheck disable=SC2086
gcc -c $flags -DLINUX -DNDEBUG -DNO_CGI -DNO_CACHING -DNO_SSL \
    -DSSL_ALREADY_INITIALIZED -DUSE_STACK_SIZE=102400 -I"$S/Lib/libhttp/include" \
    "$S/Lib/libhttp/include/civetweb.c" -o civetweb.o

for g in $gtk; do
    if [ "$g" = gtk3 ]; then packages=gtk+-3.0; else packages='gtk+-2.0 libglade-2.0'; fi
    # shellcheck disable=SC2046,SC2086
    gcc -std=gnu99 $flags -Wno-unused-function -Wno-deprecated-declarations $include -I"$S/GTK" \
        "$S/main_gtk.c" "$S"/GTK/*.c common/*.o civetweb.o $(pkg-config --cflags --libs $packages) -pthread -ldl \
        -s -o "$inst/Ventoy2Disk.$g"
done

# Qt's own tools make these files. The copies in QT/build are not used.
mkdir qt
for f in partcfgdialog ventoy2diskwindow; do
    /usr/lib/qt5/bin/uic "$S/QT/$f.ui" -o "qt/ui_$f.h"
    # A plain #include line instead of one with the path to the source.
    /usr/lib/qt5/bin/moc -f"$f.h" "$S/QT/$f.h" -o "qt/moc_$f.cpp"
done
# shellcheck disable=SC2086
for f in "$S"/QT/*.c; do
    gcc -std=gnu99 $flags $include -I"$S/QT" -c "$f" -o "qt/$(basename "$f" .c).o"
done
# shellcheck disable=SC2046,SC2086
g++ -std=gnu++11 $flags -DQT_CHECK_EUID -DQT_NO_DEBUG -Wno-deprecated-declarations $include -I"$S/QT" -Iqt \
    "$S"/QT/*.cpp qt/*.cpp qt/*.o common/*.o $(pkg-config --cflags --libs Qt5Widgets) -pthread -ldl \
    -s -o "$inst/Ventoy2Disk.qt5"

# shellcheck disable=SC2086
gcc $flags -I"$S/Core" -I/src/StickCheck -DVTOY_GUI_ARCH="\"$arch\"" \
    "$S/ventoy_gui.c" "$S/Core/ventoy_json.c" -s -o "$OUT/INSTALL/VentoyGUI.$arch"

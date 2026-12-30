# Usage: gui-tools.sh 64|32|aa64|m64e
# Plugson (the settings page), V2DServer (the installer as a web page) and vlnk.
# Same files and definitions as Plugson/build.sh, LinuxGUI/build.sh and
# Vlnk/build.sh, linked statically with musl instead of the system's glibc.
case $1 in
    64) inst=x86_64 ;; 32) inst=i386 ;; aa64) inst=aarch64 ;; m64e) inst=mips64el ;;
    *) echo "unknown machine $1" >&2; exit 1 ;;
esac
inst=$OUT/INSTALL/tool/$inst
mkdir -p "$inst"
CC='musl-gcc -static -s -std=gnu99 -O2 -D_FILE_OFFSET_BITS=64'

$CC -I/src/Vlnk/src /src/Vlnk/src/{crc32,main_linux,vlnk}.c -o "$inst/vlnk"

# web_program FOLDER_WITH_LIB OUTPUT SOURCES...
web_program() {
    local src=$1 out=$2; shift 2
    $CC -c -DLINUX -DNDEBUG -DNO_CGI -DNO_CACHING -DNO_SSL -DSQLITE_DISABLE_LFS \
        -DSSL_ALREADY_INITIALIZED -DUSE_STACK_SIZE=102400 \
        -I"$src/Lib/libhttp/include" "$src/Lib/libhttp/include/civetweb.c" -o civetweb.o
    $CC -Wall -Wno-unused-function -DSTATIC=static -DINIT= \
        -I"$src" -I"$src/Core" -I"$src/Web" -I"$src/Include" \
        -I"$src/Lib/libhttp/include" -I"$src/Lib/fat_io_lib" \
        -I"$src/Lib/xz-embedded/linux/include" -I"$src/Lib/xz-embedded/linux/include/linux" \
        -I"$src/Lib/xz-embedded/userspace" -I"$src/Lib/exfat/src/libexfat" -I"$src/Lib/exfat/src/mkfs" \
        "$@" "$src/Lib/xz-embedded/linux/lib/decompress_unxz.c" "$src"/Lib/fat_io_lib/*.c \
        civetweb.o -pthread -o "$out"
}

P=/src/Plugson/src
web_program $P "$inst/Plugson" $P/main_linux.c \
    $P/Core/ventoy_{crc32,disk,disk_linux,json,log,md5,utf,util,util_linux}.c $P/Web/*.c

L=/src/LinuxGUI/Ventoy2Disk
CC="$CC -I/src/StickCheck"
web_program $L "$inst/V2DServer" $L/main_webui.c /src/StickCheck/{stickcheck,isocheck,isomount}.c $L/Core/*.c $L/Web/*.c \
    $L/Lib/exfat/src/libexfat/*.c $L/Lib/exfat/src/mkfs/*.c

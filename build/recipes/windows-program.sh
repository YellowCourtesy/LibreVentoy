# Usage: windows-program.sh Ventoy2Disk|VentoyPlugson|VentoyVlnk x86|x64|arm64
# The programs for Windows. Same files, definitions and optimisation as the
# Release settings in their .vcxproj files, except that /Brepro replaces the
# build time with a hash of the content, and that there is no debug
# information, because that stores the folder it was built in.
program=$1 machine=$2
case $machine in
    x86) vcvars=amd64_x86 bits=32 suffix= res=32 ;;
    x64) vcvars=amd64 bits=64 suffix=_X64 res=64 ;;
    arm64) vcvars=amd64_arm64 bits=64 suffix=_ARM64 res=Arm64 ;;
    *) echo "unknown machine $machine" >&2; exit 1 ;;
esac
fat='fat_access fat_cache fat_filelib fat_format fat_misc fat_string fat_table fat_write'
# Short relative names, so that the folder does not end up in the program.
case $program in
    Ventoy2Disk)
        cp -r "$SRC/Ventoy2Disk/Ventoy2Disk/." "$SRC"/StickCheck/{{stick,iso}check.[ch],pgpcheck.c,ed25519.c} .
        rc=Ventoy2Disk.rc manifest=Ventoy2Disk$res xz=xz-embedded-20130513
        define="/DUNICODE /D_UNICODE /DVTARCH_${machine^^} /DVTBIT=$bits /DFATFS_INC_FORMAT_SUPPORT=0 /DSTATIC=static /DINIT="
        include="/I. /Ifat_io_lib /I$xz/linux/include /I$xz/linux/include/linux /I$xz/userspace /Iff14/source"
        files='StickCheckWin.c stickcheck.c isocheck.c AlertSuppress.c DiskService.c DiskService_diskpart.c DiskService_vds.c DiskService_wmsa.c Language.c
            PartDialog.c PhyDrive.c Utility.c Ventoy2Disk.c VentoyJson.c WinDialog.c YesDialog.c crc32.c process.c ventoy_cli.c
            ff14/source/diskio.c ff14/source/ff.c ff14/source/ffsystem.c ff14/source/ffunicode.c'
        for f in $fat; do files="$files fat_io_lib/$f.c"; done
        files="$files $xz/linux/lib/decompress_unxz.c"
        ;;
    VentoyPlugson)
        cp -r "$SRC/Plugson/src/." .
        cp -r "$SRC/Plugson/vs/VentoyPlugson/VentoyPlugson/." .
        rc=VentoyPlugson.rc manifest=Plugson$res xz=Lib/xz-embedded
        define='/D_MBCS /DINIT /DSTATIC=static /sdl'
        include="/I. /ICore /IWeb /IInclude /I$xz/linux/include /I$xz/linux/include/linux /I$xz/userspace /ILib/fat_io_lib /ILib/libhttp/include"
        files='main_windows.c Web/ventoy_http.c Lib/libhttp/include/civetweb.c'
        for f in crc32 disk disk_windows json log md5 utf util util_windows; do files="$files Core/ventoy_$f.c"; done
        for f in $fat; do files="$files Lib/fat_io_lib/$f.c"; done
        files="$files $xz/linux/lib/decompress_unxz.c"
        ;;
    VentoyVlnk)
        cp -r "$SRC/Vlnk/src/." .
        cp -r "$SRC/Vlnk/vs/VentoyVlnk/VentoyVlnk/." .
        rc=VentoyVlnk.rc manifest=Vlnk$res
        define='/DUNICODE /D_UNICODE /sdl'
        include=/I.
        files='crc32.c main_windows.c vlnk.c'
        ;;
esac
delay=
for f in gdi32 winspool comdlg32 advapi32 shell32 ole32 oleaut32; do delay="$delay /DELAYLOAD:$f.dll"; done
# In a response file, because the command is too long for cmd.
# shellcheck disable=SC2086
printf '%s\n' /nologo /W3 /O2 /Oi /Gy /GL /GS /MT /Brepro /DWIN32 /DNDEBUG /D_WINDOWS \
    $define $include $files > cl.rsp
cat > build.bat <<EOF
@echo off
call "%VCVARS%" $vcvars || exit /b 1
echo Compiler %VCToolsVersion%, Windows SDK %WindowsSDKVersion% > toolset.txt
rc /nologo /n /fo program.res $rc || exit /b 1
cl @cl.rsp /Fe$program$suffix.exe program.res ^
  /link /LTCG /Brepro /INCREMENTAL:NO /OPT:REF /OPT:ICF /SUBSYSTEM:WINDOWS ^
  /MANIFEST:EMBED /MANIFESTINPUT:Res\\$manifest.manifest ^
  "/MANIFESTUAC:level='requireAdministrator' uiAccess='false'" ^
  kernel32.lib user32.lib gdi32.lib winspool.lib comdlg32.lib advapi32.lib shell32.lib ole32.lib oleaut32.lib ^
  uuid.lib delayimp.lib$delay || exit /b 1
EOF
sed -i 's/$/\r/' build.bat
MSYS_NO_PATHCONV=1 cmd /d /c build.bat
mkdir -p "$OUT/INSTALL" "$OUT/toolset"
cp "$program$suffix.exe" "$OUT/INSTALL/"
tr -d '\r' < toolset.txt | tee "$OUT/toolset/$program-$machine.txt"

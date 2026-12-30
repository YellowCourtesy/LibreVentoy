# Usage: vtoyjump.sh 64|32
# vtoyjump runs inside Windows Setup or WinPE and makes the ISO visible as a
# drive. Same files, definitions and optimisation as the Release settings in
# vtoyjump/vtoyjump/vtoyjump.vcxproj. Two differences: /Brepro replaces the
# build time with a hash of the content, and there is no debug information,
# because that stores the folder it was built in.
bits=$1
if [ "$bits" = 64 ]; then
    arch=amd64 delay='delayimp.lib /DELAYLOAD:Version.dll /DELAYLOAD:VirtDisk.dll'
else
    arch=amd64_x86 delay=
fi
cp -r "$SRC/vtoyjump/vtoyjump/." .
cat > build.bat <<EOF
@echo off
call "%VCVARS%" $arch || exit /b 1
echo Compiler %VCToolsVersion%, Windows SDK %WindowsSDKVersion% > toolset.txt
set XZ=xz-embedded-20130513
cl /nologo /W3 /O2 /Oi /Gy /GL /GS /sdl /MT /Brepro ^
  /DSTATIC=static /DINIT= /DVTOY_BIT=$bits /DFATFS_INC_FORMAT_SUPPORT=0 /DWIN32 /DNDEBUG /D_CONSOLE /D_LIB /D_MBCS ^
  /Ifat_io_lib /I%XZ%\\linux\\include /I%XZ%\\linux\\include\\linux /I%XZ%\\userspace ^
  fat_io_lib\\fat_access.c fat_io_lib\\fat_cache.c fat_io_lib\\fat_filelib.c fat_io_lib\\fat_format.c ^
  fat_io_lib\\fat_misc.c fat_io_lib\\fat_string.c fat_io_lib\\fat_table.c fat_io_lib\\fat_write.c ^
  setupmon.c vtoyjump.c %XZ%\\linux\\lib\\decompress_unxz.c ^
  /Fevtoyjump$bits.exe ^
  /link /LTCG /Brepro /INCREMENTAL:NO /OPT:REF /OPT:ICF /MANIFEST:EMBED ^
  Version.lib VirtDisk.lib kernel32.lib user32.lib advapi32.lib shell32.lib ole32.lib $delay || exit /b 1
EOF
sed -i 's/$/\r/' build.bat
MSYS_NO_PATHCONV=1 cmd /d /c build.bat
mkdir -p "$OUT/INSTALL/ventoy" "$OUT/toolset"
cp "vtoyjump$bits.exe" "$OUT/INSTALL/ventoy/"
tr -d '\r' < toolset.txt | tee "$OUT/toolset/vtoyjump-$bits.txt"

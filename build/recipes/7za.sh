# Usage: 7za.sh 64|32
# The 7-Zip command line program. vtoyjump unpacks injection archives with it in
# WinPE. This is the official source. The files in ventoy/7zip, where upstream
# gets its program, are the same except for their line endings. The nmake
# options are from .github/workflows/build-tag.yml there. build-windows.sh has
# no download folder, so the workflow names one in DOWNLOADS.
bits=$1
if [ "$bits" = 64 ]; then arch=amd64 platform=x64; else arch=amd64_x86 platform=x86; fi
# xz on the Windows runner is in MSYS2.
PATH="$PATH:/c/msys64/usr/bin" tar xJf "${DOWNLOADS:?}/dl/7z2605-src.tar.xz"
# The compiler and the linker read more options from CL and LINK. /Brepro
# replaces the build time with a hash of the content.
cat > build.bat <<EOF
@echo off
call "%VCVARS%" $arch || exit /b 1
echo Compiler %VCToolsVersion%, Windows SDK %WindowsSDKVersion% > toolset.txt
set CL=/Brepro
set LINK=/Brepro
cd CPP\\7zip\\Bundles\\Alone || exit /b 1
nmake /nologo PLATFORM=$platform NEW_COMPILER=1 MY_STATIC_LINK=1 || exit /b 1
EOF
sed -i 's/$/\r/' build.bat
MSYS_NO_PATHCONV=1 cmd /d /c build.bat
mkdir -p "$OUT/INSTALL/ventoy/7z/$bits" "$OUT/toolset"
cp "CPP/7zip/Bundles/Alone/$platform/7za.exe" "$OUT/INSTALL/ventoy/7z/$bits/"
tr -d '\r' < toolset.txt | tee "$OUT/toolset/7za-$bits.txt"

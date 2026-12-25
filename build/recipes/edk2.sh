# Usage: edk2.sh x64|ia32|aa64
# EDK2 stable201911 from TianoCore, with Ventoy's programs from EDK2/edk2_mod.
postfix=$1
case $postfix in
    x64)  arch=X64;  shim=yes ;;
    ia32) arch=IA32; shim=no ;;
    aa64) arch=AARCH64; shim=no ;;
    *) echo "unknown architecture $postfix" >&2; exit 1 ;;
esac

mkdir -p EDK2 INSTALL/ventoy INSTALL/EFI/BOOT
unzip -q /dl/edk2-stable201911.zip -d EDK2
cp -a /src/EDK2/edk2_mod/edk2-edk2-stable201911 EDK2/
if [ "$shim" = yes ]; then
    # BearSSL checks the signatures for VtoyCert.c. VtoyShim.inf has the list of files.
    tar xzf /dl/bearssl-0.6.tar.gz
    shim_dir=EDK2/edk2-edk2-stable201911/MdeModulePkg/Application/VtoyShim
    cp bearssl-0.6/inc/*.h bearssl-0.6/src/{config,inner}.h $shim_dir/
    # EDK2 puts its own headers in front of every file. They define MIN and MAX too.
    sed -i '1i #undef MIN\n#undef MAX' $shim_dir/inner.h
    for f in $(sed -n 's/^ *\([a-z0-9_]*\.c\)\r*$/\1/p' $shim_dir/VtoyShim.inf); do
        [ -e "$shim_dir/$f" ] || cp bearssl-0.6/src/{ec,hash,int,codec}/"$f" $shim_dir/ 2> /dev/null || [ -e "$shim_dir/$f" ]
    done
fi
cp /src/EDK2/build.sh /src/EDK2/build_shim.sh EDK2/

# Debian's GCC makes position-independent code by default, which EDK2's GenFw
# rejects on IA32. EDK2 adds the same two flags in its own GCC5_IA32_CC_FLAGS.
sed -i '/^DEFINE GCC48_IA32_CC_FLAGS /s/ -m32 / -m32 -fno-pic -fno-pie /' \
    EDK2/edk2-edk2-stable201911/BaseTools/Conf/tools_def.template
grep -q '^DEFINE GCC48_IA32_CC_FLAGS .* -fno-pic -fno-pie ' EDK2/edk2-edk2-stable201911/BaseTools/Conf/tools_def.template

export PYTHON_COMMAND=python3
make -j"$(nproc)" -C EDK2/edk2-edk2-stable201911/BaseTools

arg=$postfix
[ "$postfix" = x64 ] && arg=
# The scripts source edksetup.sh, which needs bash and unset variables.
(cd EDK2 && bash build.sh $arg)
if [ "$shim" = yes ]; then
    (cd EDK2 && bash build_shim.sh)
fi
cp -a INSTALL "$OUT/"

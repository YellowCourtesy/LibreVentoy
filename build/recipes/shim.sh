# Usage: shim.sh
# Rocky Linux's shim 16.1 for x86-64. Microsoft signed it, so a computer with
# Secure Boot starts it. A signature cannot be built from source. So this
# builds Rocky's source package, checks that the signed files are the same
# apart from their signatures, and only then keeps the signed files.

rpmkeys --import /etc/pki/rpm-gpg/RPM-GPG-KEY-Rocky-9
rpmkeys --checksig /dl/shim-unsigned-x64-16.1-1.el9.src.rpm /dl/shim-x64-16.1-2.el9.x86_64.rpm

mkdir source built signed
(cd source && rpm2cpio /dl/shim-unsigned-x64-16.1-1.el9.src.rpm | cpio -idm --quiet)
(cd signed && rpm2cpio /dl/shim-x64-16.1-2.el9.x86_64.rpm | cpio -idm --quiet)
# git is used to apply patches, and does not work without a name.
export HOME=/build
git config --global user.name build
git config --global user.email build@localhost
rpmbuild -bb --define "_topdir /build/rpm" --define "_sourcedir /build/source" --define "dist .el9" \
    source/shim-unsigned-x64.spec
(cd built && rpm2cpio /build/rpm/RPMS/x86_64/shim-unsigned-x64-16.1-1.el9.x86_64.rpm | cpio -idm --quiet)

new=built/usr/share/shim/16.1-1.el9/x64 old=signed/boot/efi/EFI/rocky
mkdir -p "$OUT/INSTALL/EFI/BOOT"
for f in shimx64:BOOTX64.EFI mmx64:mmx64.efi; do
    python3 -I /src/build/same-except-signature.py "$old/${f%:*}.efi" "$new/${f%:*}.efi"
    install -m 644 "$old/${f%:*}.efi" "$OUT/INSTALL/EFI/BOOT/${f#*:}"
done

# VtoyShim.c calls two functions of this shim by their address.
header=/src/EDK2/edk2_mod/edk2-edk2-stable201911/MdeModulePkg/Application/VtoyShim/VtoyShim.h
for f in SHIM_LOAD_IMAGE UNHOOK_SYSTEM_SERVICES UNINSTALL_SHIM_PROTOCOLS; do
    want=$(sed -n "s/^#define NM_${f}_OFFSET  *0x\([0-9a-f]*\).*/\1/p" "$header")
    have=$(nm "$new/shimx64.efi" | awk -v f="${f,,}" '$3 == f { print $1 }')
    [ -n "$want" ] && [ -n "$have" ] && [ $((16#$want)) = $((16#$have)) ] ||
        { echo "$f is at $have, VtoyShim.h says $want" >&2; exit 1; }
done

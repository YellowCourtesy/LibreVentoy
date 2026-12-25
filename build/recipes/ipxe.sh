# iPXE 3fe683e. The archive in the repository matches ipxe.org's own.
# As in IPXE/buildipxe.sh, all of iPXE's drivers are deleted and Ventoy's files go on top.
tar -xf /src/IPXE/ipxe_org_code/ipxe-3fe683e.tar.bz2
rm -rf ipxe-3fe683e/src/bin ipxe-3fe683e/src/drivers
cp -a /src/IPXE/ipxe_mod_code/ipxe-3fe683e .
cd ipxe-3fe683e/src
# Upstream builds an ISO and takes ipxe.krn out of it. That file is ipxe.lkrn.
make -e -j"$(nproc)" bin/ipxe.lkrn BIOS_MODE=BIOS
install -D -m 644 bin/ipxe.lkrn "$OUT/INSTALL/ventoy/ipxe.krn"

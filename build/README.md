# Building the boot files from source

The files in this folder replace prebuilt binaries that upstream Ventoy keeps in its repository.

- `components.tsv` lists the components, their recipe and the repository folders they use.
- `sources.tsv` lists the official source archives with their SHA-256.
- `Dockerfile` is the build environment for the boot files: Debian 10 by image digest, with packages from a dated Debian archive. `Dockerfile.boot-arm64` and `Dockerfile.boot-mips64` add Debian's cross compilers for ARM64 and MIPS64, and `Dockerfile.freebsd` adds Clang, which can compile for FreeBSD. `Dockerfile.dragonfly` adds tools to that for reading a DragonFly ISO and making its file system. `Dockerfile.tools` is the one for Linux programs, as amd64, i386, arm64 and mips64el. The last two run on such a machine or through QEMU. The one for mips64el uses an older date of the Debian archive, because Debian dropped that architecture in 2022. `Dockerfile.gui` adds GTK and Qt to them for the desktop installers. `LinuxGUI/build_gtk.sh`, `build_qt.sh`, `EXLIB/` and `Ventoy2Disk/QT/build/` are upstream's and are not used. `Dockerfile.rocky` is Rocky Linux 9.7, for its Secure Boot loader. `Dockerfile.pack` has the tools for packing. `image.sh` builds any of them.
- `all.sh` builds everything on one computer and packs it. It replaces upstream's `docker_ci_build.sh` and `all_in_one.sh`.
- `recipes/` holds one script per project.
- `kernel-configs/` holds the kernel configurations of small distributions that cannot be downloaded as a single file.
- `build-windows.sh` does the same as `build.sh` for Windows programs, on a GitHub runner with Visual Studio 2022. Microsoft's compiler cannot be pinned, so its version is stored with the result.
- `bcd/` holds the boot configuration for WinPE as text, and the script that turns it into the format Windows reads.
- `build.sh` builds a component twice, without network access, and stops if the two results differ.
- `../test/` makes a virtual USB stick with the finished installer, starts it in QEMU and takes pictures. The workflow does this with Windows when `test_windows` is ticked. With `test_windows_installer` it installs with the Windows package on a virtual disk and starts that.
- `check-languages.py` checks that all languages have the same texts in the same order. The Windows installer needs that.
- `theme.py` makes the pictures of the boot menu theme, in the colours of [Catppuccin Mocha](https://github.com/catppuccin/palette). They are committed, so builds do not run it.
- `iso-hashes.py` collects the checksums that distributions publish for their ISO files, for `INSTALL/ventoy/iso_known.txt`. `iso-sources.tsv` has the addresses, and `iso-keys/` the keys that sign the checksums, see below. `iso-confirm.tsv` has the git repositories in which a developer signs checksums, with the keys in `iso-keys/developers/`: those checksums get the mark D and not S. The Windows files from the MVS dump get the mark t, and `iso-copy.py` puts those with a SHA-256 into the small `ventoy/iso_copy.bin` for the boot menu. Only the workflow may write the list and `iso-done.txt`, and `iso-proof.sh` checks that. `iso-keys.py` writes the keys in the simple form that the installers read, for checksum files next to an ISO. `iso-newer.py` finds the newer files of the same kind in the list, for each build. `iso-support.py` gets from endoflife.date until when versions have updates: `iso-support.tsv` says for which files, and only the workflow may write the result, `iso-support.txt`.
- `rename.py` changes the name that people see from Ventoy to LibreVentoy. `check-updates.sh` reports what is new in Ventoy. Both are for [UPDATING.md](../UPDATING.md). `ventoy-base` has the version of Ventoy that this fork is based on.
- `pack-cpio.sh` packs the Linux programs and the kernel modules into the archives Ventoy uses at boot.
- `pack.sh` packs the installers: `LibreVentoy-VERSION-linux.tar.gz` and `LibreVentoy-VERSION-windows.zip`. The editions `MicrosoftBootmgr` and `Ultraparanoia` have their name in front of the version. `pack-twice.sh` runs it twice for each edition and compares. `../test/editions.sh` checks which files each edition adds or leaves out. The result is the `installer` artifact of the run.
- `shim-hashes.py`, `sign-list.py`, `fbx64.sha256` and `same-except-signature.py` are for Secure Boot, see [SecureBoot.md](../SecureBoot.md). `../test/bootlist.py` tests the check of the signed list, and `../test/isocheck.py` the check of ISO files.
- `key.sh` prints the cache key: a hash of the recipe, the sources and the build environment.

The workflow `ci.yml` is started by hand. It stores results in the `build-cache` release under their cache key and signs a record of where each was built. A result is used again only if its key matches and that record checks out.

## Making a release

1. Raise the second part of `VENTOY_VERSION` in `INSTALL/grub/grub.cfg` and push. 1.1.19-1.41 is version 1.41 of LibreVentoy, based on Ventoy 1.1.19.
2. Start `ci.yml` by hand on the branch, with "release" ticked.
3. Approve the step "signing" when GitHub asks.
4. The run makes a draft release with all packages. Its text is `release.md` with the part of [CHANGELOG.md](../CHANGELOG.md) about this version, so write that part first. Without it the run stops at the start. Then publish the draft on GitHub, with "Set as the latest release" ticked: by number alone, GitHub may take an older version such as 1.17.1 for the latest.

The run stops at the start if this version already has a release or a draft.

## What has been checked about the sources

- GRUB 2.04: the signature by Daniel Kiper is good.
- The keys in `iso-keys/`: from the web servers of Fedora, Debian, Kali, AlmaLinux, Rocky Linux, Qubes OS, Gentoo, CentOS and Oracle over HTTPS. The keys of Ubuntu, Linux Mint and openSUSE and the old ones of Fedora come from keyserver.ubuntu.com, and their fingerprints are the ones on the websites of these distributions. secureblue: from isos.secureblue.dev, with the fingerprint from secureblue.dev/verification. GParted Live and Clonezilla: from keys.openpgp.org, with the fingerprints from gparted.org/gpg-verify.php and clonezilla.org/gpg-verify.php. `bazzite.pub` is the `cosign.pub` of github.com/ublue-os/bazzite. `aurora.sigstore` and `bluefin.sigstore` are no keys, but say which workflow on GitHub signs: the one in the certificate of Bluefin's signature, which its download page links to, and the repository that Aurora's documentation names. The calculation for Ed25519 signatures in `StickCheck/ed25519.c` is TweetNaCl, public domain, with its address and checksum at the start of the file. The keys in `iso-keys/iso-files/` sign whole ISO files. Alpine Linux, Proxmox and Tails: from their own web servers. Arch Linux, Artix Linux, CachyOS and Manjaro: from keyserver.ubuntu.com, with the fingerprints from archlinux.org/download, artixlinux.org/download.php, wiki.cachyos.org and the package `manjaro-keyring`. EndeavourOS: the three keys that signed its ISO files, from its package `endeavouros-keyring`, which marks them as trusted. One signing subkey is only on keyserver.ubuntu.com. The keys in `iso-keys/developers/` are personal ones and not in the package. The two for Rocky Linux are of Louis Abel, from https://git.resf.org/label.gpg, where Rocky's git server lists the keys of that account. The RSA key is also on keyserver.ubuntu.com. No page of rockylinux.org that we found has their fingerprints.
- iPXE: the archive in `IPXE/` is identical to the official commit.
- EDK2 and wimboot: downloaded from the projects' GitHub pages. Only the SHA-256 is checked.
- EfiFs: downloaded from GitHub at a fixed commit. Its GRUB copy is identical to the official Git commit.
- BusyBox, device-mapper, cryptsetup, libfuse, zlib and zstd 1.6.0: the signatures by their maintainers are good.
- lz4 1.8.1.2, zstd 1.4.4, XZ Utils 5.0.4 and lzo 2.10, for `unsquashfs`: downloaded from the projects. Only the SHA-256 is checked. The first two are identical to the archives upstream kept in its repository. So is every source file of XZ Utils. Upstream had lzo 2.08 with three small edits. 2.10 has the one that matters, a fix for GCC 6.
- shim 16.1: Rocky Linux's signatures on both packages are checked in the build. The source package was compiled with the compilers of Rocky Linux 9.7 and 9.8. Both times the result was identical to Rocky's own unsigned package, and to the signed files without their signatures.
- BearSSL 0.6, for the check in `fbx64.efi`: downloaded from the project. Only the SHA-256 is checked. The security fixes made since then are in parts that are not used here.
- GNU Unifont 17.0.05 and 7-Zip 26.05: downloaded from ftp.gnu.org and from the 7-Zip project's GitHub page. Only the SHA-256 is checked. Upstream uses `7za.exe` from `ventoy/7zip`. The source there is identical to the official one, apart from line endings.
- squashfs-tools 4.4, vblade and XZ Embedded: Ventoy changed these. The differences to the official source were listed and match what Ventoy needs them for. In squashfs-tools and vblade, the function that reads an ISO stored in several pieces was wrong and is fixed here. Upstream's script for Alpine Linux could not start the "virt" edition, which is fixed too.
- exFAT 1.3.0: the two release archives from the project's GitHub page. Only the SHA-256 is checked. Ventoy changes one line, which the recipe adds.
- The FAT library in `vtoycli/fat_io_lib`: compared with its GitHub repository. The code is the same apart from one unused include and one type cast in `fat_filelib.c`.
- The web pages of Plugson and the web installer: every file of jQuery 2.1.4, Bootstrap 3.3.5, AdminLTE 2.3.0, DataTables 1.10.7, Font Awesome 4.4.0, Ionicons 2.0.1 and Chart.js 1.0.2 was compared with the packages on npm. They are identical, apart from line endings, except for these edits by Ventoy: fonts, spacing and some removed rules in the AdminLTE style sheets, one font size in `bootstrap.min.css`, and a different email pattern in `jquery.validate.min.js` 1.14.0. Lines that would load two scripts from another web site in old Internet Explorer were removed here.
- Plugson and the web installer also contain LibHTTP 1.8 and exFAT 1.3.0, compared with the official releases. LibHTTP is identical in the web installer. Plugson adds two checks so that the folder `www/` can come from its own archive. exFAT is changed to write to a disk that is already open. Their FAT library and XZ Embedded match the copies above, apart from logging and type casts.
- The Windows installer also contains FatFs 0.14, compared with the official release. Ventoy changed its settings, the position and label of the partition it formats, and two places where a number could overflow. Its FAT library and XZ Embedded match the copies above, apart from logging and one string function.
- FreeBSD: the source archives of seven releases, from FreeBSD's archive server. Their SHA-256 is the one in the `MANIFEST` file of each release. The server has no HTTPS. All seven hashes were confirmed with FreeBSD's own list in its ports repository on GitHub (`misc/freebsd-release-manifests`, in the branches of that time).
- `geom_ventoy.ko`: every rebuilt module asks for the same FreeBSD version as upstream's, and uses the same kernel functions. The only difference is `memcpy` in the 32-bit module for FreeBSD 9, which a different compiler version adds. pfSense and ClonOS are built on development versions of FreeBSD. Their modules are compiled from the sources of the next release, with the version number changed. They have not been tried.
- MidnightBSD: the source archives of four releases. Their SHA-256 is the one in the `MANIFEST` file of each release, which its server has over HTTPS. The modules for versions 1 and 2 ask for the same version as upstream's or an earlier one of the same series. They use three or four kernel functions more, because upstream's were compiled from older code.
- DragonFly BSD 6.4.2: the ISO comes from the project's server over HTTPS and matches its MD5 list. The source archive is the tag `v6.4.2` on the project's GitHub page. `init` and `dmsetup` in the start disk are compiled here. They are linked with DragonFly's own libraries as they are on the ISO: `libc`, `libutil`, `libprop`, `libkiconv` and the ones of its compiler. Those are not rebuilt.
- Linux kernels for `dm-mod.ko`: the hashes are the ones in kernel.org's `sha256sums.asc`, and so is the one of the real-time patch. For Vine Linux 6.5 it is the distribution's source package. Its server has no HTTPS. The kernel archive and the 4.4.52 patch inside it are identical to kernel.org's. Vine's own patches were not reviewed. The configurations of LibreELEC and Lakka come from their repositories, at the tag of the release. Those in `kernel-configs/` come from `crux/kernel/` in crux-3.5.iso and `isolinux/config` in dragora-3.0-x86_64-beta1-live.iso. `vine-6.5.symvers` holds the 233 lines the module uses of `Module.symvers` in `kernel-devel-4.4.52-2vl6.x86_64.rpm` of Vine Linux 6.5. The checksums of the 47 functions the rebuilt module offers are the ones listed there.
- `dm-mod.ko`: every rebuilt module is for the same kernel as upstream's. The kernel functions they use are the same, except for some that depend on the compiler, and except for Lakka 3.1. Upstream's module for it also needs `dax.ko`, which Lakka's own configuration turns off.
- `plt32-to-pc32.py` changes one kind of mark in the finished modules, because kernels before 4.16 do not know the one Debian's assembler writes.
- Syslinux 6.03: downloaded from kernel.org. Its signature has not been checked, because the signing key could not be found.

## Building one component by hand

    build/image.sh boot
    build/fetch-sources.sh sources grub-x86_64-efi
    build/build.sh grub-x86_64-efi sources out

## Tested systems

In virtual computers only, not on real hardware yet. "Starts" means that the system came up to its login, desktop or installer.

- 64-bit x86, BIOS and UEFI: Alpine Linux 3.20, Windows Server 2022 Setup
- 64-bit x86, UEFI with Secure Boot: Alpine Linux 3.20 and Debian 13.8
- 64-bit x86: FreeBSD 14.5 and 15.2, MidnightBSD 2 to 4, DragonFly BSD 6.4.2, LibreELEC 9.2.0 and 10.0.1, Lakka 3.1, CRUX 3.5, Dragora 3.0 beta 1, Vine Linux 6.5
- MIPS64: only the installer, not starting from the stick

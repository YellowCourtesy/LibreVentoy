# Building the boot files from source

The files in this folder replace prebuilt binaries that upstream Ventoy keeps in its repository.

- `components.tsv` lists the components, their recipe and the repository folders they use.
- `sources.tsv` lists the official source archives with their SHA-256.
- `Dockerfile` is the build environment for the boot files: Debian 10 by image digest, with packages from a dated Debian archive. `Dockerfile.tools` is the one for Linux programs, as amd64 and i386. `Dockerfile.pack` has the tools for packing. `image.sh` builds any of them.
- `recipes/` holds one script per project.
- `build-windows.sh` does the same as `build.sh` for Windows programs, on a GitHub runner with Visual Studio 2022. Microsoft's compiler cannot be pinned, so its version is stored with the result.
- `bcd/` holds the boot configuration for WinPE as text, and the script that turns it into the format Windows reads.
- `build.sh` builds a component twice, without network access, and stops if the two results differ.
- `../test/` makes a virtual USB stick with the finished installer, starts it in QEMU and takes pictures. The workflow does this with Windows when `test_windows` is ticked.
- `pack-cpio.sh` packs the Linux programs into the archives Ventoy adds to a Linux initramfs.
- `pack.sh` packs everything into `ventoy-VERSION-linux.tar.gz`, the installer. The workflow packs it twice and compares. The result is the `installer` artifact of the run.
- `key.sh` prints the cache key: a hash of the recipe, the sources and the build environment.

The workflow `ci.yml` is started by hand. It stores results in the `build-cache` release under their cache key and signs a record of where each was built. A result is used again only if its key matches and that record checks out.

## What has been checked about the sources

- GRUB 2.04: the signature by Daniel Kiper is good.
- iPXE: the archive in `IPXE/` is identical to the official commit.
- EDK2 and wimboot: downloaded from the projects' GitHub pages. Only the SHA-256 is checked.
- EfiFs: downloaded from GitHub at a fixed commit. Its GRUB copy is identical to the official Git commit.
- BusyBox, device-mapper, cryptsetup, libfuse, zlib and zstd 1.6.0: the signatures by their maintainers are good.
- The archives in `SQUASHFS/SRC`: zstd 1.4.4 and lz4 are identical to the official files. `liblzma-master.zip` is XZ Utils 5.0.4 with every source file identical to the official release. lzo 2.08 has three small edits that are not marked: one word in `configure` and `configure.ac`, and a setting for GCC 6 in `lzodefs.h`.
- squashfs-tools 4.4, vblade and XZ Embedded: Ventoy changed these. The differences to the official source were listed and match what Ventoy needs them for.
- exFAT 1.3.0: the two release archives from the project's GitHub page. Only the SHA-256 is checked. Ventoy changes one line, which the recipe adds.
- The FAT library in `vtoycli/fat_io_lib`: compared with its GitHub repository. The code is the same apart from one unused include and one type cast in `fat_filelib.c`.
- Syslinux 6.03: downloaded from kernel.org. Its signature has not been checked, because the signing key could not be found.

## Building one component by hand

    build/image.sh boot
    build/fetch-sources.sh sources grub-x86_64-efi
    build/build.sh grub-x86_64-efi sources out

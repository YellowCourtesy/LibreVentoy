# Building the boot files from source

The files in this folder replace prebuilt binaries that upstream Ventoy keeps in its repository.

- `components.tsv` lists the components, their recipe and the repository folders they use.
- `sources.tsv` lists the official source archives with their SHA-256.
- `Dockerfile` is the build environment: Debian 10 by image digest, with packages from a dated Debian archive.
- `recipes/` holds one script per project.
- `build.sh` builds a component twice, without network access, and stops if the two results differ.
- `key.sh` prints the cache key: a hash of the recipe, the sources and the build environment.

The workflow `ci.yml` is started by hand. It stores results in the `build-cache` release under their cache key and signs a record of where each was built. A result is used again only if its key matches and that record checks out.

## What has been checked about the sources

- GRUB 2.04: the signature by Daniel Kiper is good.
- iPXE: the archive in `IPXE/` is identical to the official commit.
- EDK2 and wimboot: downloaded from the projects' GitHub pages. Only the SHA-256 is checked.
- EfiFs: downloaded from GitHub at a fixed commit. Its GRUB copy is identical to the official Git commit.
- Syslinux 6.03: downloaded from kernel.org. Its signature has not been checked, because the signing key could not be found.

## Building one component by hand

    docker build -t libreventoy-build build
    build/fetch-sources.sh sources grub-x86_64-efi
    build/build.sh grub-x86_64-efi sources out

#!/bin/bash
# Build everything on this computer and pack the installers.
# Usage: all.sh [FOLDER [SIGNATURE]]
#
# The installers end up in FOLDER (default: out). Finished components are kept
# in FOLDER/components under their cache key, so a second run only builds what
# changed. The workflow ci.yml does the same on GitHub, in parallel.
#
# SIGNATURE is the file EFI/BOOT/fbx64.lst from the second partition of a stick.
# With it you can make the same signed package again.
#
# Needs an x86-64 Linux computer with docker, git, curl, xz and osslsigncode.
# - The ARM64 and MIPS64 components run in QEMU. Your system must have it
#   registered for foreign programs (package qemu-user-static).
# - The Windows components need Microsoft's compiler, which does not run here.
#   They are downloaded from this project's build cache. GitHub's command line
#   tool "gh" checks the record that says the workflow built them.
#   Instead, you can put your own from build-windows.sh into FOLDER/components.
# Set REPO to use the build cache of another copy of this repository.
set -euo pipefail
cd "$(dirname "$0")/.."
REPO=${REPO:-YellowCourtesy/LibreVentoy}
out=$(realpath -m "${1:-out}")
signature=${2:+$(realpath "$2")}
mkdir -p "$out/components" "$out/sources"

# The cache keys come from the last commit.
if ! git diff --quiet HEAD -- . ; then
    echo "There are changes that are not committed. Commit them first." >&2
    exit 1
fi
missing=
for tool in docker curl xz osslsigncode; do command -v "$tool" > /dev/null || missing="$missing $tool"; done
[ -z "$missing" ] || { echo "Please install:$missing" >&2; exit 1; }
for arch in aarch64 mips64el; do
    [ -e "/proc/sys/fs/binfmt_misc/qemu-$arch" ] ||
        { echo "QEMU for $arch is not registered. Install qemu-user-static." >&2; exit 1; }
done

images=
while IFS=$'\t' read -r name env _; do
    file=$name-$(build/key.sh "$name").tar.xz
    if [ -e "$out/components/$file" ]; then
        echo "== $name: already there"
        continue
    fi
    echo "== $name"
    new=$out/components/new
    rm -rf "$new"
    mkdir "$new"
    if [ "$env" = windows ]; then
        command -v gh > /dev/null || { echo "Please install gh, or put $file into $out/components." >&2; exit 1; }
        gh release download build-cache -R "$REPO" -p "$file" -D "$new"
        gh attestation verify "$new/$file" -R "$REPO" --signer-workflow "$REPO/.github/workflows/ci.yml"
    else
        case " $images " in *" $env "*) ;; *) build/image.sh "$env"; images="$images $env" ;; esac
        build/fetch-sources.sh "$out/sources" "$name"
        build/build.sh "$name" "$out/sources" "$new/files"
        tar --sort=name --owner=0 --group=0 --numeric-owner --mtime=@0 -cJf "$new/$file" -C "$new/files" .
    fi
    mv "$new/$file" "$out/components/"
    rm -rf "$new"
done < <(grep -v '^#' build/components.tsv)

build/pack-twice.sh "$out/components" "$out" "$signature"

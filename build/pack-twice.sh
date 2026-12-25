#!/bin/bash
# Pack the installers twice from finished components and compare the results.
# Usage: pack-twice.sh FOLDER_WITH_COMPONENTS OUTPUT_FOLDER [SIGNATURE]
# The components are the NAME-KEY.tar.xz files that ci.yml and all.sh make.
# SIGNATURE is the file that sign-list.py made, or EFI/BOOT/fbx64.lst from a
# stick with a signed package. Without it the package is not signed, see SecureBoot.md.
# With LIST_ONLY=1 the only output is fbx64.list, which is what to sign.
# Needs docker, and curl and osslsigncode for the file from Microsoft.
set -euo pipefail
repo=$(cd "$(dirname "$0")/.." && pwd)
parts=$(realpath "$1") out=$(realpath -m "$2")
. "$repo/build/date.sh"

"$repo/build/image.sh" pack
bash "$repo/microsoft/fetch.sh"
tmp=$(mktemp -d)
trap 'docker run --rm -v "$tmp:/t" libreventoy-pack rm -rf /t/tree /t/1 /t/2; rm -rf "$tmp"' EXIT
mkdir "$tmp/tree"
for f in INSTALL IMG COPYING LANGUAGES LinuxGUI Plugson Unix Vlnk; do cp -r "$repo/$f" "$tmp/tree/"; done
while IFS=$'\t' read -r name _; do
    tar xJf "$parts/$name-$("$repo/build/key.sh" "$name").tar.xz" -C "$tmp/tree"
done < <(grep -v '^#' "$repo/build/components.tsv")
if [ -n "${3:-}" ]; then cp "$3" "$tmp/tree/fbx64.sig"; fi
for i in 1 2; do
    docker run --rm --network none --hostname "pack$i" -e SOURCE_DATE_EPOCH -e LIST_ONLY -v "$repo:/src:ro" \
        -v "$tmp/tree:/tree" -v "$tmp/$i:/out" libreventoy-pack bash /src/build/pack.sh /tree /out
done
diff -r "$tmp/1" "$tmp/2"
mkdir -p "$out"
cp "$tmp"/1/* "$out/"

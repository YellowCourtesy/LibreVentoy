#!/bin/bash
# Build a component for Windows twice, in two different folders, and compare.
# Usage: build-windows.sh COMPONENT OUTPUT_FOLDER
# Runs in Git Bash on a Windows computer with Visual Studio 2022. Microsoft's
# compiler cannot be pinned like a container. The recipe writes its version
# next to the result.
set -euo pipefail
repo=$(cd "$(dirname "$0")/.." && pwd)
name=$1
mkdir -p "$2"
out=$(cd "$2" && pwd)
recipe=$(grep -P "^$name\t" "$repo/build/components.tsv" | cut -f3) || { echo "unknown component $name" >&2; exit 1; }

# Path from Microsoft's documentation of vswhere.
vswhere="/c/Program Files (x86)/Microsoft Visual Studio/Installer/vswhere.exe"
vs=$("$vswhere" -latest -version '[17.0,18.0)' -products '*' \
    -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath | tr -d '\r')
[ -n "$vs" ] || { echo "Visual Studio 2022 with the C++ tools was not found" >&2; exit 1; }
export VCVARS="$vs\\VC\\Auxiliary\\Build\\vcvarsall.bat"

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
for pass in one two-in-a-longer-folder; do
    mkdir -p "$tmp/$pass/out" "$tmp/$pass/build"
    echo "== $name, pass $pass"
    (
        export SRC=$repo OUT=$tmp/$pass/out
        cd "$tmp/$pass/build"
        # shellcheck disable=SC2086
        bash -euo pipefail "$repo/build/recipes/${recipe%% *}.sh" ${recipe#* }
    )
done
if ! diff -r "$tmp/one/out" "$tmp/two-in-a-longer-folder/out"; then
    echo "$name: the two builds differ, so nothing is kept" >&2
    exit 1
fi
cp -r "$tmp/one/out/." "$out/"
echo "$name: both builds match"
(cd "$out" && find . -type f | sort | xargs sha256sum)

#!/bin/bash
# Build the container image of an environment from components.tsv.
# Usage: image.sh boot|boot-arm64|freebsd|dragonfly|tools64|tools32|toolsaa64|gui64|gui32|guiaa64|pack
# A different Debian mirror can be set in MIRROR.
set -euo pipefail
cd "$(dirname "$0")"
args=(${MIRROR:+--build-arg MIRROR="$MIRROR" --network host} -t "libreventoy-$1")
case $1 in
    boot) docker build "${args[@]}" -f Dockerfile . ;;
    boot-arm64|freebsd) "./$(basename "$0")" boot && docker build "${args[@]}" -f "Dockerfile.$1" . ;;
    dragonfly) "./$(basename "$0")" freebsd && docker build "${args[@]}" -f Dockerfile.dragonfly . ;;
    pack) docker build "${args[@]}" -f Dockerfile.pack . ;;
    # Debian 10 as in Dockerfile, for amd64, i386 and arm64. The last
    # one needs an ARM64 computer, or QEMU for running ARM64 programs.
    tools64) docker build "${args[@]}" --platform linux/amd64 -f Dockerfile.tools \
        --build-arg BASE=debian:buster-slim@sha256:bb3dc79fddbca7e8903248ab916bb775c96ec61014b3d02b4f06043b604726dc . ;;
    tools32) docker build "${args[@]}" --platform linux/386 -f Dockerfile.tools \
        --build-arg BASE=i386/debian:buster-slim@sha256:1d381c503f3393cbfed458c91c06ded677acef1c33b1328a983130b59197535b . ;;
    toolsaa64) docker build "${args[@]}" --platform linux/arm64 -f Dockerfile.tools \
        --build-arg BASE=debian:buster-slim@sha256:7c4d2a7d6cf0863888c4dbe1207211c5a7c2eaa6374a51b5d4cc02dd0dd95099 . ;;
    gui64) "./$(basename "$0")" tools64 && docker build "${args[@]}" --platform linux/amd64 --build-arg BASE=libreventoy-tools64 -f Dockerfile.gui . ;;
    gui32) "./$(basename "$0")" tools32 && docker build "${args[@]}" --platform linux/386 --build-arg BASE=libreventoy-tools32 -f Dockerfile.gui . ;;
    guiaa64) "./$(basename "$0")" toolsaa64 && docker build "${args[@]}" --platform linux/arm64 --build-arg BASE=libreventoy-toolsaa64 -f Dockerfile.gui . ;;
    *) echo "unknown environment $1" >&2; exit 1 ;;
esac

#!/bin/bash
# Build the container image of an environment from components.tsv.
# Usage: image.sh boot|tools64|tools32|pack
# A different Debian mirror can be set in MIRROR.
set -euo pipefail
cd "$(dirname "$0")"
args=(${MIRROR:+--build-arg MIRROR="$MIRROR" --network host} -t "libreventoy-$1")
case $1 in
    boot) docker build "${args[@]}" -f Dockerfile . ;;
    pack) docker build "${args[@]}" -f Dockerfile.pack . ;;
    # Debian 10 as in Dockerfile, for amd64 and for i386.
    tools64) docker build "${args[@]}" --platform linux/amd64 -f Dockerfile.tools \
        --build-arg BASE=debian:buster-slim@sha256:bb3dc79fddbca7e8903248ab916bb775c96ec61014b3d02b4f06043b604726dc . ;;
    tools32) docker build "${args[@]}" --platform linux/386 -f Dockerfile.tools \
        --build-arg BASE=i386/debian:buster-slim@sha256:1d381c503f3393cbfed458c91c06ded677acef1c33b1328a983130b59197535b . ;;
    *) echo "unknown environment $1" >&2; exit 1 ;;
esac

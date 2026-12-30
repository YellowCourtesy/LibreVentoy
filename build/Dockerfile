# The build environment. Everything in it comes from Debian: the base image is
# fixed by digest, and packages come from one dated snapshot of Debian's archive
# that apt checks against Debian's signing keys.
#
# Debian 10 because its GCC 8 is close to the compilers GRUB 2.04 and EDK2
# 201911 were written for.
FROM debian:buster-slim@sha256:bb3dc79fddbca7e8903248ab916bb775c96ec61014b3d02b4f06043b604726dc

ARG SNAPSHOT=20240701T000000Z
ARG MIRROR=http://snapshot.debian.org
RUN printf 'deb %s/archive/debian/%s buster main\ndeb %s/archive/debian-security/%s buster/updates main\n' "$MIRROR" "$SNAPSHOT" "$MIRROR" "$SNAPSHOT" > /etc/apt/sources.list \
 && rm -f /etc/apt/sources.list.d/* \
 && apt-get -o Acquire::Check-Valid-Until=false -o Acquire::Retries=5 update \
 && apt-get install -y --no-install-recommends \
        autoconf automake autopoint bc binutils-dev bison build-essential flex \
        gawk gcc-multilib libiberty-dev gettext git help2man iasl libfreetype6-dev \
        liblzma-dev lzma-dev mtools nasm patch perl pkg-config python python3 \
        python3-distutils texinfo ttf-unifont unzip uuid-dev \
        xorriso xz-utils zlib1g-dev \
 && rm -rf /var/lib/apt/lists/*

ENV LC_ALL=C TZ=UTC

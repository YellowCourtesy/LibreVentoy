#!/bin/bash
# Runs inside the build container. Usage: in-container.sh RECIPE [ARGS]
# The work folder is always /build, because some of these programs store the
# path they were compiled in.
set -euo pipefail
export OUT=/out SOURCE_DATE_EPOCH
umask 022
recipe=$1; shift
mkdir /build
cd /build
source "/src/build/recipes/$recipe.sh" "$@"

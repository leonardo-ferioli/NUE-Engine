#!/usr/bin/env bash
# Runs build-redist.sh inside an OLD distribution, so the packages run on that distribution and on everything newer.
#
#   packaging/build-redist-container.sh [--image ubuntu:22.04] [build-redist.sh options, e.g. --static-cxx --out dist]
#
# glibc is forward compatible only: a program linked on a new distribution asks for that distribution's symbol versions and does not
# start on an older one ("version `GLIBC_2.43' not found"). The image therefore decides the oldest system the packages support.
# Its glibc must not be newer than the one of any image that clean-container-test.sh is run with.
#
# Uses docker or podman, whichever exists. The packages are written to --out, relative to the repository, and belong to the calling user.
# build/ is a temporary volume inside the container: an existing build tree of this machine (newer compiler and glibc) is neither used
# nor changed.
set -euo pipefail

image=ubuntu:22.04
if [ "${1:-}" = --image ]; then image="${2:?--image needs a value}"; shift 2; fi
case "${1:-}" in -h|--help) sed -n '2,12p' "$0"; exit 0 ;; esac

here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../../../.." && pwd)"
engine="$(command -v docker || command -v podman || true)"
[ -n "$engine" ] || { echo "neither docker nor podman is installed" >&2; exit 1; }

# The same SDL3 development packages as the linux-x64 job, plus what a runner image already has. CMake comes from PyPI because the
# version 6 of CMakePresets.json needs CMake 3.25 and Ubuntu 22.04 has 3.22.
inside='set -eu
export DEBIAN_FRONTEND=noninteractive
apt-get update -qq
apt-get install -y -qq --no-install-recommends build-essential ninja-build pkg-config python3-pip ca-certificates git \
    libasound2-dev libpulse-dev libpipewire-0.3-dev libx11-dev libxext-dev libxcursor-dev libxi-dev libxrandr-dev libxss-dev \
    libxfixes-dev libxtst-dev libwayland-dev libxkbcommon-dev libdbus-1-dev libudev-dev >/dev/null
python3 -m pip install --quiet --disable-pip-version-check "cmake==3.31.6"
git config --global --add safe.directory "*"
trap "chown -R \"$OWNER\" \"$OUT\" 2>/dev/null || true" EXIT
ldd --version | head -n 1
src/platform/linux/packaging/build-redist.sh "$@"'

# --out is needed here too, to hand the files back to the calling user
out=dist
args=("$@")
for ((i = 0; i < ${#args[@]}; ++i)); do
    if [ "${args[$i]}" = --out ]; then out="${args[$((i + 1))]:?--out needs a value}"; fi
done
case "$out" in /*) echo "--out must be relative to the repository" >&2; exit 2 ;; esac

echo "== build-redist.sh in $image ($(basename "$engine"))"
mkdir -p "$repo/build" "$repo/$out"
"$engine" run --rm -v "$repo:$repo" -v "$repo/build" -w "$repo" -e "OWNER=$(id -u):$(id -g)" -e "OUT=$repo/$out" "$image" bash -c "$inside" build-redist "$@"

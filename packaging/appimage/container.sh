#!/bin/sh
# Runs a command in the AppImage build container (packaging/Containerfile), with podman (or docker).
# The folder holding the Dahlia, SCESS, Space-Visualiser and Space-Visualiser-Data-Files repositories
# is mounted at the same path, so paths work the same inside and outside the container.
#
#   ../Dahlia/packaging/appimage/container.sh Scripts/Package_AppImage.sh --arch x64
#
# The image (dahlia-appimage:24.04) is built the first time, or again with --rebuild.
set -eu
DAHLIA="$(cd "$(dirname "$0")/../.." && pwd)"
WORKSPACE="$(dirname "$DAHLIA")"
IMAGE=dahlia-appimage:24.04

if command -v podman >/dev/null 2>&1; then
    ENGINE=podman
    # Rootless podman maps the container's root to this user, so the files it writes are ours
    USER_ARGS=""
elif command -v docker >/dev/null 2>&1; then
    ENGINE=docker
    USER_ARGS="--user $(id -u):$(id -g)"
else
    echo "container.sh: podman or docker is needed (sudo apt install podman)" >&2
    exit 1
fi

if [ "${1:-}" = --rebuild ] || ! $ENGINE image inspect "$IMAGE" >/dev/null 2>&1; then
    [ "${1:-}" = --rebuild ] && shift
    $ENGINE build -t "$IMAGE" -f "$DAHLIA/packaging/Containerfile" "$DAHLIA/packaging"
fi
[ $# -gt 0 ] || exit 0

# shellcheck disable=SC2086 # USER_ARGS is a list of words
exec $ENGINE run --rm -i $USER_ARGS \
    -e HOME=/tmp -e "JOBS=${JOBS:-}" \
    -v "$WORKSPACE:$WORKSPACE" -w "$(pwd)" \
    "$IMAGE" "$@"

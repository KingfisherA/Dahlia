#!/bin/sh
# Installs libDahlia (the Runtime component: no headers or static libraries) from a Dahlia build
# (build-dahlia.sh) into an application's AppDir, as <AppDir>/usr/lib/libDahlia.so.<major>.<minor>,
# with the GLFW 3.4 build-dahlia.sh installed in the same prefix, so that linuxdeploy bundles it
# rather than the system's GLFW 3.3.
#
#   install-dahlia-runtime.sh <Dahlia build dir> <AppDir>
set -eu
[ $# -eq 2 ] || { echo "usage: install-dahlia-runtime.sh <Dahlia build dir> <AppDir>" >&2; exit 1; }
cmake --install "$1" --component Runtime --prefix "$2/usr"
PREFIX=$(sed -n 's/^CMAKE_INSTALL_PREFIX:PATH=//p' "$1/CMakeCache.txt")
mkdir -p "$2/usr/lib"
for lib in "$PREFIX"/lib/libglfw.so.3*; do
    [ -e "$lib" ] || { echo "install-dahlia-runtime.sh: no libglfw.so.3 in $PREFIX/lib" >&2; exit 1; }
    cp -a "$lib" "$2/usr/lib/"
done

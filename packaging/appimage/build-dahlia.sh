#!/bin/sh
# Builds Dahlia (Release, without DahliaInfo) for an application's AppImage and installs it into a
# staging prefix, where the application's find_package(Dahlia) finds it (DAHLIA_INSTALL_DIR).
# GLFW 3.4 is built first, into the same prefix: Ubuntu 24.04 has 3.3, which has no Wayland
# backend in its package and no glfwInitVulkanLoader. It is shared, with both the Wayland and X11
# backends, as in the Flatpak (../flatpak/deps/glfw.yml); install-dahlia-runtime.sh bundles it.
# Run in the AppImage build container (container.sh), from the application's packaging script.
#
#   build-dahlia.sh --arch arm64|x64 --build <dir> --prefix <dir>
#
# The application's AppDir then gets only libDahlia (install-dahlia-runtime.sh).
# Dahlia uses no C++ modules: the container's CMake (3.28) would otherwise scan the C++20 sources for
# them, which needs clang-scan-deps, not in Ubuntu 24.04's clang package.
set -eu
DAHLIA="$(cd "$(dirname "$0")/../.." && pwd)"
ARCH= BUILD= PREFIX=
while [ $# -gt 0 ]; do
    case "$1" in
        --arch) ARCH=$2; shift 2 ;;
        --build) BUILD=$2; shift 2 ;;
        --prefix) PREFIX=$2; shift 2 ;;
        *) echo "build-dahlia.sh: unknown option $1" >&2; exit 1 ;;
    esac
done
[ -n "$ARCH" ] && [ -n "$BUILD" ] && [ -n "$PREFIX" ] || {
    echo "usage: build-dahlia.sh --arch arm64|x64 --build <dir> --prefix <dir>" >&2; exit 1; }

# ---- GLFW 3.4 -------------------------------------------------------------------------------------
GLFW_VERSION=3.4
GLFW_SHA256=b5ec004b2712fd08e8861dc271428f048775200a2df719ccf575143ba749a3e9
GLFW_DIR="$BUILD/_deps/glfw"
GLFW_SRC="$GLFW_DIR/glfw-$GLFW_VERSION"
if [ ! -f "$GLFW_SRC/CMakeLists.txt" ]; then
    mkdir -p "$GLFW_DIR"
    ZIP="$GLFW_DIR/glfw-$GLFW_VERSION.zip"
    wget -q -O "$ZIP" "https://github.com/glfw/glfw/releases/download/$GLFW_VERSION/glfw-$GLFW_VERSION.zip"
    echo "$GLFW_SHA256  $ZIP" | sha256sum -c - >/dev/null || {
        echo "build-dahlia.sh: glfw-$GLFW_VERSION.zip does not have the expected checksum" >&2
        rm -f "$ZIP"; exit 1; }
    python3 -m zipfile -e "$ZIP" "$GLFW_DIR"
    rm -f "$ZIP"
fi
"$DAHLIA/cmake.sh" --arch "$ARCH" -S "$GLFW_SRC" -B "$GLFW_DIR/build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DBUILD_SHARED_LIBS=ON -DGLFW_BUILD_WAYLAND=ON -DGLFW_BUILD_X11=ON \
    -DGLFW_BUILD_EXAMPLES=OFF -DGLFW_BUILD_TESTS=OFF -DGLFW_BUILD_DOCS=OFF \
    "-DCMAKE_INSTALL_PREFIX=$PREFIX"
"$DAHLIA/cmake.sh" --build "$GLFW_DIR/build" ${JOBS:+-j "$JOBS"}
"$DAHLIA/cmake.sh" --install "$GLFW_DIR/build"

# ---- Dahlia ---------------------------------------------------------------------------------------
# glfw3_DIR: the GLFW above, not the system's 3.3 (also in a build folder that found that before)
"$DAHLIA/cmake.sh" --arch "$ARCH" -S "$DAHLIA" -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_CXX_SCAN_FOR_MODULES=OFF -DDH_BUILD_INFO_APP=OFF "-DCMAKE_INSTALL_PREFIX=$PREFIX" \
    "-Dglfw3_DIR=$PREFIX/lib/cmake/glfw3"
"$DAHLIA/cmake.sh" --build "$BUILD" ${JOBS:+-j "$JOBS"}
"$DAHLIA/cmake.sh" --install "$BUILD"

#!/bin/sh
# CMake wrapper for macOS and Linux (./cmake.ps1 on Windows); every argument is passed through to
# cmake.
#
#   macOS: Homebrew's lapack on CMAKE_PREFIX_PATH; the compiler is AppleClang (Xcode's default).
#   Linux: clang and clang++. Dahlia is compiled with Clang only (see CMakeLists.txt); a build
#          directory first configured with another compiler must be deleted.
case "$(uname -s)" in
    Darwin)
        export CMAKE_PREFIX_PATH=/opt/homebrew/opt/lapack
        ;;
    Linux)
        export CC=clang CXX=clang++
        ;;
    *)
        echo "cmake.sh: unsupported system '$(uname -s)' (use ./cmake.ps1 on Windows)" >&2
        exit 1
        ;;
esac

# Route compiles through ccache when it is installed; CMake reads these at configure time
if command -v ccache >/dev/null 2>&1; then
    export CMAKE_C_COMPILER_LAUNCHER=ccache
    export CMAKE_CXX_COMPILER_LAUNCHER=ccache
fi

exec cmake "$@"

# Ubuntu Linux port: summary

What was done to build and run Dahlia on Ubuntu Linux (December 2026). Tested on Ubuntu 26.04.1
LTS, **ARM64** (aarch64), in a VMware Fusion VM on a MacBook Pro.

## Toolchain and dependencies

| Piece | How |
|---|---|
| Compiler | **Clang 21.1** (Ubuntu's `clang`) with libstdc++, and `lld` for ThinLTO in Release. Clang is enforced: see [Clang only](#clang-only) |
| Generator | Ninja 1.13, CMake 4.2 |
| Libraries | Ubuntu packages, found by CMake's config files or find modules (no vcpkg, no changes to `CMakeLists.txt`): Boost.Filesystem 1.90, GLFW 3.4, GLM, GLEW 2.2, FreeType 2.14 |
| Vulkan | `libvulkan-dev` (loader and headers), `glslc` (shader compiler), `vulkan-validationlayers` |
| Software rendering | Mesa 26.2 from Ubuntu: llvmpipe (OpenGL) and lavapipe (Vulkan, `mesa-vulkan-drivers`) |
| Submodules | ImGui, SPIRV-Cross and msdfgen. `Libraries/vcpkg` is not needed on Linux |

```sh
sudo apt install cmake ninja-build clang lld pkg-config glslc \
  libboost-filesystem-dev libglfw3-dev libglm-dev libglew-dev libfreetype-dev \
  libvulkan-dev mesa-vulkan-drivers vulkan-tools vulkan-validationlayers mesa-utils
git submodule update --init Libraries/ImGui Libraries/SPIRV-Cross Libraries/msdfgen
```

## Building and installing

Use `./cmake.sh`, the wrapper macOS already used, which now tells macOS from Linux. Plain
`cmake` works as well, and `Scripts/Configure_LinuxX64.sh [Debug|Release]` still configures
`./build` with Clang (despite its name, it works on ARM64 too).

```sh
./cmake.sh -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug   # or Release
./cmake.sh --build build
./cmake.sh --install build                                  # to ./install
```

The existing CMake needed no Linux-specific changes:

- The install prefix already defaults to `./install`.
- The `d` debug postfix already lets Debug and Release share one prefix.
- `DH_ENABLE_VULKAN` turns itself on when the loader is found.
- Metal is Apple only.
- The `Intrinsics.h` AVX code is already limited to x86-64.

Install layout (Debug and Release both installed into `./install`):

```
install/
  include/Dahlia/       engine headers (42; backend implementation headers are not installed)
  include/ImGui/        Dear ImGui core headers
  lib/libDahlia.so      libDahliad.so       engine (shared): links to libDahlia.so.0.1 -> libDahlia.so.0.1.0
  lib/libDahliaTools.a  libDahliaToolsd.a   (static)
  lib/libImGui.a        libImGuid.a         (static)
  lib/cmake/Dahlia/     DahliaConfig.cmake, ConfigVersion, Targets (+ -debug/-release), DahliaShaders.cmake
```

Another application uses it exactly as on Windows/macOS:

```cmake
find_package(Dahlia CONFIG REQUIRED)        # -DCMAKE_PREFIX_PATH=/path/to/Dahlia/install
target_link_libraries(MyApp PRIVATE Dahlia::Dahlia Dahlia::ImGui)
dahlia_compile_shaders(MyApp SOURCES shaders/Foo.comp)   # optional, needs glslc
```

Unlike Windows, nothing has to be copied next to the executable. CMake puts `<prefix>/lib` in the
executable's build-tree `RUNPATH`, so it finds `libDahlia.so`. If you install the application
somewhere else, set its `INSTALL_RPATH` or use `LD_LIBRARY_PATH`. `libDahlia.so` only depends on
system libraries (Boost, GLFW, GLEW, FreeType, the Vulkan loader, GLVND's `libOpenGL`/`libGLX`).

## Clang only

On Windows, Clang is forced by `cmake.ps1` (clang-cl). On macOS and Linux it is now forced too, both
by the wrapper and by CMake itself:

- **`cmake.sh`** checks `uname -s`:
  - Darwin: it exports Homebrew's `CMAKE_PREFIX_PATH`, as before. AppleClang is Xcode's default.
  - Linux: it exports `CC=clang CXX=clang++`.
  - Anything else: it exits with an error that points Windows users to `cmake.ps1`.

  ccache is still used when it is installed.
- **`CMakeLists.txt`**, before `project()`: on a Linux host without a toolchain file, it sets
  `CMAKE_C_COMPILER`/`CMAKE_CXX_COMPILER` to `clang`/`clang++` (found with `find_program`) unless
  they were given with `-D`. So plain `cmake` gets Clang even with `CC=gcc CXX=g++` in the
  environment.
- **`CMakeLists.txt`**, after `project()`: for C and C++, the configure stops with an error if
  `CMAKE_<LANG>_COMPILER_ID` doesn't match `Clang`. Clang, AppleClang and clang-cl all match.
  The error says how to fix it: use the wrappers, or pass clang, and delete a build directory
  that was configured with another compiler.

Tested on Linux:
- Plain `cmake` with `CC=gcc CXX=g++` gives Clang 21.
- `cmake.sh` gives Clang 21.
- `-DCMAKE_CXX_COMPILER=g++` is rejected.
- The existing `./build` reconfigures unchanged.

The wrapper's macOS and other-system branches were checked by putting a fake `uname` on `PATH`.
They have not been run on a Mac.

Space Visualiser has the same changes (see its `UbuntuPort.md`).

## Source fixes

- **`OpenGLContext.cpp`: accept `GLEW_ERROR_NO_GLX_DISPLAY`.**
  - The problem: on a Wayland session GLFW uses its native Wayland backend, so the GL context is
    EGL. Ubuntu's GLEW is a GLX build. `glewInit()` loads every core GL function and then fails in
    its extra GLX-extension step, because there is no GLX display. GLEW 2.2 has no message for
    that error code, so Dahlia used to report `[DH::OpenGLContext] Unknown error`. The device
    limits were then never read, so `4x multisampling is not supported (the most is 1x)` followed.
  - Why ignoring it is safe: GLVND dispatches the loaded functions to the current context whether
    it is EGL or GLX, and Dahlia uses no GLX extensions.
  - The check is behind `#ifdef GLEW_ERROR_NO_GLX_DISPLAY`, so other platforms are unaffected.
  - Alternatives that were not needed: forcing GLFW onto X11 with
    `glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_X11)`, or using an EGL build of GLEW. Both
    Wayland (EGL) and X11/XWayland (GLX) are verified below.
  - To run on X11 in a Wayland session, set `XDG_SESSION_TYPE=x11` **and** unset
    `WAYLAND_DISPLAY`. With only `WAYLAND_DISPLAY` unset, GLFW 3.4 still connects to Wayland's
    default socket (`wayland-0`). This was missed at first: the "X11" runs then were really
    Wayland runs. They were redone with both variables, checking that the process had
    `libGLX_mesa` loaded and that its window was in the X11 window tree.
- **`Events/KeyEvents.h`: added `#include <cstdint>`.** It uses `uint32_t`. MSVC's and libc++'s
  headers include `<cstdint>` indirectly, so it compiled there; with libstdc++ the header does not
  compile on its own. The installed-header test found this.

## Documentation

- `README.md`: Ubuntu prerequisites, a Linux build section (`cmake.sh`, Clang only) with the
  software-rendering environment variables, and Linux file names in the install table. The
  requirements now say Clang only.
- `cmake/DahliaInstall.cmake`, `cmake/DahliaConfig.cmake.in`: the comments now mention the Linux
  libraries and the RPATH behaviour.

## Software rendering in the VM

On Linux no build option is needed; it is all chosen at runtime:

| Backend | Default in this VM | Override |
|---|---|---|
| OpenGL | **SVGA3D** (VMware's Mesa driver, hardware accelerated), OpenGL 4.3 Core | `LIBGL_ALWAYS_SOFTWARE=1` → llvmpipe, OpenGL 4.6 Core |
| Vulkan | **lavapipe** (`llvmpipe (LLVM 22.1.2, 128 bits)`), Vulkan 1.4. It is the only Vulkan device, because VMware SVGA has no Vulkan driver | `VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.json` forces it on machines with a GPU |

Unlike the Windows VM, **OpenGL is hardware accelerated here**, because Ubuntu's Mesa ships
VMware's `vmwgfx`/SVGA3D Gallium driver.

## Verification

- Clean Debug and Release (ThinLTO) builds with Clang 21: 165 steps, no warnings from Dahlia
  code. (Before Clang was enforced, a GCC 15 Debug build also had no warnings.)
- `DahliaInfo` results (all in Debug; the default OpenGL and Vulkan runs in Release too):

  | Run | Result |
  |---|---|
  | `--opengl` (Wayland/EGL) | Selected SVGA3D, OpenGL 4.3. Capture written |
  | `--opengl` with `LIBGL_ALWAYS_SOFTWARE=1` | Selected llvmpipe, OpenGL 4.6. Capture written |
  | `--opengl` on X11/XWayland (`XDG_SESSION_TYPE=x11`, `WAYLAND_DISPLAY` unset; GLX, `libGLX_mesa` loaded) | Selected SVGA3D. Capture written |
  | `--vulkan` (Wayland, and X11 as above) | Selected llvmpipe (lavapipe). All 3 compute self-tests PASS. Capture written. `VK_LAYER_KHRONOS_validation` was loaded (confirmed with `VK_LOADER_DEBUG=layer`) and reported nothing |
  | `--metal` | Clean error: "not available in this build" |

  The SVGA3D, llvmpipe and lavapipe captures look the same. Fewer than 0.05% of the bytes differ
  by more than 8/255, all on anti-aliased edges.
- A test consumer project (outside the tree) used `find_package(Dahlia)` against `./install`. It
  used `Dahlia::Dahlia`, `Dahlia::ImGui`, `Dahlia::DahliaTools`, `dahlia_compile_shaders`, glm,
  and Boost through `PathUtils`.
  - It built in Debug (linking `libDahliad.so`) and Release (linking `libDahlia.so`).
  - It ran 30 frames with an ImGui window on both OpenGL and Vulkan, in both configurations, and
    exited cleanly.
- Every installed `include/Dahlia` header (42) compiles on its own against the installed package.

## Debian packages

`cmake/DahliaPackaging.cmake` (included on Linux only) sets up CPack, so a Release build makes
`.deb` packages with the standard `package` target:

```sh
./cmake.sh -B build-release -DCMAKE_BUILD_TYPE=Release
cmake --build build-release --target package      # or: cd build-release && cpack
sudo apt install ./build-release/libdahlia_0.1.0-1_arm64.deb ./build-release/libdahlia-dev_0.1.0-1_arm64.deb
```

| Package | Contents |
|---|---|
| `libdahlia` | `/usr/lib/libDahlia.so.0.1.0` and its `libDahlia.so.0.1` SONAME link. It has a `shlibs` file and an `ldconfig` trigger |
| `libdahlia-dev` | Headers, `libDahliaTools.a`, `libImGui.a`, the `libDahlia.so` link and `/usr/lib/cmake/Dahlia`, so `find_package(Dahlia CONFIG)` works with no `CMAKE_PREFIX_PATH`. Depends on `libglm-dev` and `libboost-filesystem-dev`, and recommends `glslc` |
| `dahlia-info` | `/usr/bin/DahliaInfo` |

- **Components:** the install rules in `DahliaInstall.cmake` are now split into `Runtime`,
  `Development` and `Info` components, one package each. DahliaInfo's rule is `EXCLUDE_FROM_ALL`,
  so `cmake --install` still installs only the library, headers and CMake package to `./install`.
- **Versioned library:** on Linux `libDahlia` now has `VERSION 0.1.0` and `SOVERSION 0.1`, so
  applications record `libDahlia.so.0.1`. The minor version is in the SONAME because 0.x minor
  versions may break compatibility (`SameMinorVersion` in the CMake package).
- **Dependencies:** `dpkg-shlibdeps` works them out from the binaries (GLFW, GLEW, FreeType,
  Boost, Vulkan loader, GL). Binaries are stripped, and the maintainer field is `DH_PACKAGE_MAINTAINER`
  (default `Kingfishera`).
- **Space Visualiser and SCESS:** both packages depend on `libdahlia (>= 0.1.0), libdahlia (<< 0.2~)`.

Checked: the three packages were unpacked into a scratch root. DahliaInfo linked the packaged
`libDahlia.so.0.1`, and a test application configured with `CMAKE_PREFIX_PATH` set to that root's
`/usr` found Dahlia from `libdahlia-dev` and built. Installing them with `apt` was not tried here
(no root access).

## Known issues / follow-ups

- **`GraphicsApp::mViewportName` defaults to empty** while `mRenderViewport` defaults to `true`.
  On every platform, an application that does not set a viewport name in `OnInit` (DahliaInfo
  does) hits ImGui's `Begin` assertion in Debug and crashes in Release. A non-empty default such
  as `"Viewport"` would fix it. Not changed, as it is not Linux-specific.
- **Symbol visibility**: on Linux (as on macOS) `DH_API` is empty and everything in `libDahlia.so`
  is exported, including the statically linked ImGui, SPIRV-Cross and msdfgen. Building with
  `-fvisibility=hidden` and a `__attribute__((visibility("default")))` `DH_API` would match the
  Windows export list and shrink the symbol table.
- `Scripts/Configure_LinuxX64.sh` is named for x64 but is architecture-neutral; `cmake.sh` makes it
  unnecessary.
- Running `DahliaInfo` from the repo root rewrites the tracked `imgui.ini`.
- Not verified: an x86-64 Linux build (nothing here is ARM-specific), and macOS/Windows rebuilds
  after the two small source fixes (both are platform-neutral).
- Nothing has been committed yet.

# Windows port: summary

What was done to build and run Dahlia on Windows ARM64 (December 2026), and then Windows x64
(see "Windows x64" at the end).

## Toolchain and dependencies

| Piece | How |
|---|---|
| Compiler | **clang-cl** (VS 2026's "C++ Clang Compiler for Windows" component, `VC\Tools\Llvm\ARM64\bin`) and `lld-link`, with MSVC 14.52's ARM64 headers, C++ library and `/MD` runtime. Dahlia, its vcpkg libraries, Space Visualiser and SCESS are all compiled with it |
| Generator | Ninja (the copy that ships with VS) |
| Libraries | vcpkg in manifest mode: submodule at `Libraries/vcpkg`, `vcpkg.json` (Boost.Filesystem, GLFW, GLM, FreeType), triplet `arm64-windows-clangcl` (below) |
| Vulkan SDK | LunarG 1.4.363.1, ARM64 **and** x64, from `Scripts/Install-VulkanSDK.ps1` (needs admin), installed to `C:\VulkanSDK\<ver>-ARM64` and `C:\VulkanSDK\<ver>-X64`. The version is pinned in `Scripts/VulkanSDKVersion.txt` |
| Software rendering | Mesa 26.3.1 (llvmpipe + lavapipe) from `Scripts/Install-Mesa.ps1` (no admin) to `C:\Mesa\ARM64` |

## `./cmake.ps1` wrapper

Every CMake command goes through `./cmake.ps1`, which passes its arguments on to CMake. First it:

1. Finds VS with vswhere and enters the ARM64 developer shell.
2. Sets `VULKAN_SDK` and puts its `Bin` folder on PATH.
3. Sets `VCPKG_ROOT`, the vcpkg triplets and `DH_MESA_DIR`.
4. Fetches the submodules and bootstraps vcpkg if they are missing.
5. When configuring, adds `-G Ninja`, clang-cl as the C and C++ compiler, the vcpkg toolchain,
   the triplets and `VCPKG_OVERLAY_TRIPLETS=cmake/triplets`.

It restores the caller's environment afterwards and returns CMake's exit code. Native commands run
with `ErrorActionPreference=Continue`, because PowerShell 5.1 otherwise treats stderr as an error
when the caller redirects it.

```powershell
./cmake.ps1 -S . -B build [-DDH_USE_MESA=ON]
./cmake.ps1 --build ./build             # quote a pass-through '--'
./cmake.ps1 --install ./build           # installs to ./install
```

## The `arm64-windows-clangcl` vcpkg triplet

`cmake/triplets/arm64-windows-clangcl.cmake` is an overlay triplet that builds static libraries
with the DLL C runtime, as `arm64-windows-static-md` does, but compiles them with clang-cl. It is
used as both the target and the host triplet.

- `VCPKG_LOAD_VCVARS_ENV ON`: vcpkg enters the VS developer environment for each port. Ports
  with a chainloaded toolchain do not get it by default.
- `clang-cl-toolchain.cmake`, the chainloaded toolchain, finds `clang-cl.exe` in VS's
  `VC\Tools\Llvm\ARM64\bin` and then includes vcpkg's `scripts/toolchains/windows.cmake`.
- Resource scripts are compiled with `rc.exe` and `CMAKE_NINJA_CMCLDEPS_RC OFF`. Otherwise
  CMake's Ninja generator preprocesses `.rc` files through the C compiler with `rc`'s flags,
  and clang-cl rejects `/c65001` (freetype's `ftver.rc`).

Space Visualiser and SCESS have copies of the same two files.

## CMake changes

- **Metal**: `DH_METAL_CPP_DIR` is Apple only, and SPIRV-Cross MSL is only built when Metal is
  enabled. Every Metal header (and `MetalImpl.cpp`) has an `#error` on non-Apple platforms. No
  Metal sources appear in the Windows build graph.
- **MSVC defaults** (`dahlia_target_defaults`):
  - `/utf-8 /Zc:__cplusplus /Zc:preprocessor /permissive-`. clang-cl ignores `/Zc:preprocessor`,
    because its preprocessor already conforms, and warns about it once per source. Space
    Visualiser and SCESS pass it to `cl` only.
  - `/wd4251 /wd4275` (warnings about exported classes with STL members and bases)
  - `NOMINMAX`, `WIN32_LEAN_AND_MEAN` and `_CRT_SECURE_NO_WARNINGS`
- **Install** (`cmake/DahliaInstall.cmake`, `cmake/DahliaConfig.cmake.in`, option `DH_INSTALL`):
  - The prefix defaults to `./install`.
  - Files: `bin/Dahlia.dll` (+ `.pdb`), `lib/{Dahlia,DahliaTools,ImGui}.lib`,
    `include/Dahlia` and `include/ImGui`, and `lib/cmake/Dahlia` (Config, ConfigVersion, Targets,
    DahliaShaders).
  - Debug builds use a `d` postfix, so Debug and Release can share one prefix.
  - Targets are `Dahlia::Dahlia`, `Dahlia::DahliaTools` and `Dahlia::ImGui`, with matching aliases
    in-tree.
  - The config calls `find_dependency` for glm and Boost.Filesystem (used by public headers).
  - Backend implementation headers (`Platform/{Metal,OpenGL,Vulkan,GLFW}`) and the broken
    `GUI/ImSpinner.h` are not installed.
- **Interface changes**: include directories use `BUILD_INTERFACE`/`INSTALL_INTERFACE`.
  `Boost::filesystem` is now PUBLIC (needed by `PathUtils.h`). (GLEW has since been replaced by
  the vendored GLAD loader, whose include directory is PRIVATE.)
- **`DahliaShaders.cmake`**: a missing glslc is only an error when `dahlia_compile_shaders` is
  called.
- **DahliaInfo runtime DLLs**: these are copied by an always-run target (`DahliaInfoRuntimeDlls`),
  not by a POST_BUILD step. Ninja skips relinking the exe when only the DLL's code changes, so the
  POST_BUILD copy could leave an old DLL in place.
- **`DH_USE_MESA` / `DH_MESA_DIR`** (Windows): copies Mesa's DLLs, minus its `vulkan-1.dll`, next
  to `DahliaInfo.exe`. Turning the option off removes `opengl32.dll` again.

## `DH_API` (DLL exports)

The rules are now documented in `src/Dahlia/Dahlia-API.h`: export classes and free functions that
are defined in `.cpp` files, and the base classes of exported classes. Do not export enums,
templates, inline functions or header-only classes.

- Added: `GLFWDisplayBase`.
- Removed from:
  - enums: `EventType`, `MouseButton`, `GraphicsAPI`, `ConsoleColour`;
  - inline functions in `Maths.h`;
  - `hash_pair`;
  - header-only classes `PathUtils` and `AppRender`, which caused unresolved `__imp_` symbols in
    applications.
- DahliaTools (static) uses a new empty `DH_TOOLS_API` macro (`Tools/Tools-API.h`). Fixed
  `DH_API class Thread`.

## Source fixes

- Missing includes: `<string>` in `Layer.h`, `<algorithm>` in `Camera2D.h`.
- `Intrinsics.h`: `<immintrin.h>` and the AVX code are x86-64 only.
- `Console.cpp`: fixed the include path (the code is dead unless `PLATFORM_WIN` is defined).
- `GLFWDisplayBase`: throws with GLFW's reason when window creation fails (it used to crash on a
  null window).
- `OpenGLContext`: logs the selected renderer and GL version.
- `DahliaInfo` `main`: catches initialisation errors and reports them instead of aborting.

## Software rendering (Mesa)

- mesa-dist-win has no ARM64 build, and vcpkg's `mesa` port can't build lavapipe for ARM64.
  `Install-Mesa.ps1` therefore:
  - resolves MSYS2's `mingw-w64-clang-aarch64-mesa` and its dependencies from the `clangarm64`
    package database;
  - checks each package's SHA-256;
  - installs only the DLLs, Vulkan driver files and licences.

  `-Arch X64` uses the `clang64` repository instead, and `-Uninstall` reverses everything.
- **Vulkan**: lavapipe is registered through the user environment variable `VK_ADD_DRIVER_FILES`.
  The loader ignores `HKCU\SOFTWARE\Khronos\Vulkan\Drivers`, and HKLM needs admin.
- **OpenGL**: needs `-DDH_USE_MESA=ON`, so that Mesa's `opengl32.dll` is next to the exe.
- Harmless messages: `ZINK: failed to choose pdev`, and the loader's "Registry lookup failed".

## Verification

- A clean ARM64 build (165 steps) has no warnings from Dahlia code. `Dahlia.dll` has machine type
  `AA64` and about 1000 exports.
- Every installed public header compiles on its own.
- A consumer project using `find_package(Dahlia)`, `dahlia_compile_shaders`, ImGui, Tools, Boost
  and glm builds and runs in Debug and Release.
- Results in the VM (VMware SVGA 3D has no GL or Vulkan):

  | Backend | Result |
  |---|---|
  | `--opengl` | Selected `llvmpipe (LLVM 23.1.5)`, OpenGL 4.6 Core. Capture written |
  | `--vulkan` | Selected `llvmpipe` (lavapipe). All 3 compute self-tests PASS. Capture written |
  | `--metal` | Clean error: "not available in this build" |

- Not verified: the macOS build. The CMake changes are Windows-only or apply to both platforms,
  but they have not been built on macOS.

## Known issues / follow-ups

- **Vulkan validation**: `UNASSIGNED-non-acquired-swapchain-image-used` (a layout transition on a
  swapchain image that was not acquired) appeared once, in the first lavapipe run. It is probably a
  timing issue around swapchain recreation. Not fixed.
- **Boost in the public API**: `PathUtils.h` is Dahlia's only Boost use (`initial_path`).
  Switching it to `std::filesystem` would drop Boost from the public interface and from consumers.
- **`GUI/ImSpinner.h`**: does not compile against ImGui 1.92 (`ImFont::FindGlyph` moved to
  `ImFontBaked`). It is unused and not installed.
- **x64 Mesa under emulation**: see the x64 section. lavapipe's JIT code stops with an illegal
  instruction under the ARM64 machine's x64 emulation.
- `Scripts/Configure_WinX64.ps1` is superseded by `cmake.ps1 -Arch x64`.

## Windows x64 (December 2026)

x64 is built with the same wrapper, compiled with clang-cl, for **CPUs with AVX2**
(`/arch:AVX2`: Haswell, Zen and later). On the ARM64 VM it is cross-compiled and the x64 programs
run under Windows' x64 emulation.

```powershell
./cmake.ps1 -Arch x64 -S . -B build-x64-release "-DCMAKE_BUILD_TYPE=Release"
./cmake.ps1 --build ./build-x64-release
./cmake.ps1 --install ./build-x64-release        # to ./install-x64 (Debug: build-x64, same prefix)
```

- **`cmake.ps1 -Arch arm64|x64`**: the argument is removed before CMake sees it. `--build` and
  `--install` take the architecture from the build folder's `VCPKG_TARGET_TRIPLET`, so only
  configure needs it. The default is arm64. For x64 it:
  - enters the developer environment with `-arch=x64 -host_arch=<this machine>`, which gives the
    x64 libraries;
  - uses the `C:\VulkanSDK\<ver>-X64` SDK and `C:\Mesa\X64`;
  - installs to `./install-x64` unless `CMAKE_INSTALL_PREFIX` is given.
- **Cross-compiling**: on an ARM64 machine the native ARM64 clang-cl compiles for x64
  (`CMAKE_<LANG>_COMPILER_TARGET=x86_64-pc-windows-msvc`). `CMAKE_SYSTEM_NAME=Windows` and
  `CMAKE_SYSTEM_PROCESSOR=AMD64` are set too, so that `CMAKE_SYSTEM_PROCESSOR` is the target's.
  On an x64 machine none of this is added.
- **AVX2 everywhere**: `/arch:AVX2` reaches every target (Dahlia, ImGui, SPIRV-Cross, msdfgen,
  DahliaInfo) through `CFLAGS`/`CXXFLAGS`, which CMake reads into `CMAKE_C_FLAGS`/
  `CMAKE_CXX_FLAGS` when a build folder is first configured. vcpkg's libraries get it through
  the triplet.
- **`cmake/triplets/x64-windows-clangcl.cmake`**: as the arm64 triplet, plus
  `VCPKG_C_FLAGS`/`VCPKG_CXX_FLAGS` set to `/arch:AVX2`. It chainloads
  `clang-cl-x64-toolchain.cmake`, which sets the x64 compiler target and then includes the
  unchanged `clang-cl-toolchain.cmake`. Keeping that file unchanged keeps the arm64 ports' ABI
  hashes, so they are not rebuilt. The host triplet stays the machine's own
  (`arm64-windows-clangcl`), so build tools run natively.
- **Mesa x64**: `Scripts/Install-Mesa.ps1 -Arch X64 -NoVulkanRegistration` (MSYS2 `clang64`).
  It is not registered, so the ARM64 setup is unchanged.

Verified on the ARM64 VM:

- Release and Debug build cleanly, with only the existing third-party warnings: clang-cl's unused
  `/Zc:preprocessor` and msdfgen's `fopen`. Both are installed to `install-x64`.
- `Dahlia.dll`, `DahliaInfo.exe` and the vcpkg libraries are `x86_64` (`llvm-readobj`).
  `Dahlia.dll` uses AVX registers (ymm).
- The emulator runs AVX2, FMA, BMI2 and F16C code: CPUID reports them, and a test program using
  them runs.
- `DahliaInfo --vulkan` with x64 lavapipe (`VK_ADD_DRIVER_FILES` pointing at
  `C:\Mesa\X64`'s `lvp_icd` json) selects llvmpipe. It then stops with `0xC000001D` (illegal
  instruction) in a module with no name: code that lavapipe's LLVM JIT generated, which the
  emulator does not accept. The same happens with `LP_NATIVE_VECTOR_WIDTH=128`. This needs a real
  x64 machine (or GPU) to check; the ARM64 build runs on the ARM64 Mesa.

## `cmake.ps1`: reconfiguring keeps the folder's architecture (December 2026)

Configuring an existing build folder again without `-Arch` used to fall back to arm64. For an x64
folder (`./cmake.ps1 -S . -B build-x64-release`), that rewrote the cached vcpkg triplet to arm64,
and the next build linked x64 objects against the ARM64 libraries. A configure now reads the
architecture from the cache of its `-B` folder, as `--build` and `--install` already did. The same
change is in Space Visualiser's and SCESS's `cmake.ps1`.

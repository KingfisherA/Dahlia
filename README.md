<p align="center">
  <img src="Icons/Dahlia%20Icon.svg" alt="Dahlia" width="200">
</p>

<h1 align="center">Dahlia</h1>

<p align="center">A cross-platform C++20 graphics engine with OpenGL, Vulkan and Metal backends.</p>

---

Dahlia puts one graphics API in front of three backends:

| Backend    | Version | Platforms              |
|------------|---------|------------------------|
| OpenGL     | 4.1     | All (always built)     |
| Vulkan     | 1.3     | Wherever a Vulkan SDK/loader is found |
| Metal      | -       | macOS                  |

Each backend follows OpenGL's conventions, so application code is the same whichever one is
used. Shaders are written once as Vulkan-style GLSL (`#version 450`) and compiled offline to SPIR-V
with `glslc`. At load time, [SPIRV-Cross](https://github.com/KhronosGroup/SPIRV-Cross) translates
them to GLSL 410 for OpenGL or MSL for Metal. The engine also includes
[Dear ImGui](https://github.com/ocornut/imgui) (docking branch) for UI, multi-channel signed
distance field text ([msdfgen](https://github.com/Chlumsky/msdfgen) and FreeType), MSAA,
2D/3D cameras and a layer stack.

**DahliaInfo** is the demo application. It renders a scene and shows the active renderer, vendor,
shading language version, frame rate and camera controls.

## Compute shaders

Compute shaders, storage buffers and storage images are supported on **Vulkan and Metal only**. On OpenGL 4.1
(which has no compute) every compute entry point throws, and `GPULimits::supportsCompute` is
`false`. Write compute shaders as GLSL `.comp` files and compile them with `dahlia_compile_shaders`
like any other shader.

```cpp
auto buffer = Buffer::Create({ count * sizeof(uint32_t), BufferUsage::Storage });
auto layout = BindGroupLayout::Create({ { 0, ShaderResourceType::StorageBuffer, ShaderStage::Compute } });
auto group  = BindGroup::Create(layout, { BindGroupEntry::StorageBuffer(0, buffer) });

ComputePipelineDesc desc;
desc.computeShader    = ShaderModule::Create(ShaderStage::Compute, spirv);
desc.bindGroupLayouts = { layout };
auto pipeline = ComputePipeline::Create(desc);

// On the frame's command list, outside a render pass (or inside GPUContext::SubmitCompute)
cmd.BindPipeline(*pipeline);
cmd.BindGroup(0, *group);
cmd.Dispatch((count + pipeline->GetWorkgroupSize().x - 1) / pipeline->GetWorkgroupSize().x);

buffer->Read(results.data(), count * sizeof(uint32_t)); // Blocking readback
```

Compute shaders can also write `image2D`/`image3D` storage images. Create the texture with
`TextureUsage::SampledStorage` in a storage format (R32F, RG32F, RGBA8, RGBA16F or RGBA32F),
declare the matching format qualifier in the shader (e.g. `layout(rgba8) uniform writeonly image2D`)
and bind it with `BindGroupEntry::StorageImage(binding, texture, mipLevel)`. Storage images are
compute only. After the dispatch the texture can be sampled as usual.

Barriers are inserted automatically. Draws and dispatches recorded after a dispatch see its
writes, and `Buffer::Read` returns them. DahliaInfo runs a compute self-test at startup and shows
the result in its *Scene Information* panel.

### Headless compute

Libraries and command line tools can use compute without a window:

```cpp
GPUContext::CreateHeadless(GraphicsAPI::Metal);   // or GraphicsAPI::Vulkan (1.3)
GPUContext::Get()->SubmitCompute([&](CommandList& cmd) { /* BindPipeline, Dispatch ... */ });
GPUContext::Get()->DestroyContext();
```

A headless context never initialises GLFW, so it can be created on any thread. The Vulkan backend
creates its device straight away, with no surface and no swapchain. A headless context can't
create a `Display`.

### Precision

- `GPULimits::supportsFloat64` is true on Vulkan devices with `shaderFloat64`, which is then
  enabled. It is always false on Metal, because Apple GPUs have no fp64.
- Metal compiles shaders with fast math by default. Pass `ShaderCompileFlags::PreciseMath` to
  `ShaderModule::Create` to compile with `MTLMathModeSafe` instead. Error-free transformations,
  such as double-float arithmetic, need this. On Vulkan, mark those expressions `precise` in GLSL.

## Multisampling (MSAA)

Set `FramebufferSpecification::samples` to 2, 4 or 8 (check
`GPULimits::SupportsSampleCount`; 4 is available everywhere). The framebuffer renders into hidden
multisampled attachments and resolves its colour attachments when the render pass ends.
`GetAttachmentTexture()` returns the resolved single sample texture, so you can sample it, show it with
`ImGui::Image` or read it back as usual.

```cpp
auto fb = Framebuffer::Create({ 1280, 720, 4, { FramebufferAttachment(Format::RGBA8),
                                                FramebufferAttachment(Format::D24S8) } });
desc.targetLayout = fb->GetLayout(); // Pipelines must match the framebuffer's sample count
```

- An existing colour texture attached to a multisampled framebuffer is the resolve target.
- Multisampled depth is not resolved. It only lasts for the render pass, and existing depth
  textures can't be attached.
- Binding a pipeline whose sample count differs from the render pass target throws.
- `GraphicsApp::SetViewportSamples(n)` recreates the viewport framebuffer between frames, then
  calls `OnViewportRecreated()` so you can rebuild pipelines. DahliaInfo uses 4x by default and
  has an MSAA selector in *Scene Information*.

## Text

`FontManager` builds glyph atlases from any FreeType font, and `Text` draws them in one instanced
draw call. The default `GlyphRenderingMode::MSDF` generates a multi-channel signed distance field
(MTSDF) with msdfgen. It stays sharp, corners included, at any size, so one atlas at about 48 px per em
covers every text size. `GlyphRenderingMode::Bitmap` produces plain anti-aliased coverage bitmaps.

```cpp
FontManager fonts;
auto atlas = fonts.CreateFontAtlas(Font("MyFont.ttf"), 48); // UTF-8 glyph set, ASCII by default

auto text = Text::Create(framebuffer->GetLayout());
text->AddText("Hello, world!", { .position = { 16, 16 }, .size = 32, .maxWidth = 400,
                                 .colour = { 1, 1, 1, 1 },
                                 .alignment = TextLayoutInfo::Alignment::Centre });
text->LayoutText(*atlas);
// In a render pass: text space here is the target in pixels, y down
text->DrawText(cmd, glm::ortho(0.0f, width, height, 0.0f, -1.0f, 1.0f));
```

- Layout works in em units, scaled by `size`.
- Lines break at `\n`, and at word boundaries when `maxWidth` is set.
- Alignment can be left, centre, right or justified.
- Kerning comes from the font's `kern` table. Fonts that only have GPOS kerning are not kerned.
- `FontManager::MeasureText` returns the size of the laid out box.
- Code points missing from the atlas fall back to U+FFFD or `?`.

## Requirements

- CMake 3.24 or newer, and Ninja
- Clang with C++20: AppleClang on macOS, clang-cl on Windows, clang on Linux. Other compilers
  (GCC, MSVC's `cl`) are rejected when configuring
- `glslc`, from the [Vulkan SDK](https://vulkan.lunarg.com) or shaderc
- Boost (filesystem), GLFW 3, GLM and FreeType. The OpenGL loader (GLAD) is vendored in
  `Libraries/glad`
- Optional: the Vulkan SDK (Vulkan backend) and
  [metal-cpp](https://developer.apple.com/metal/cpp/) (Metal backend)

On macOS with Homebrew:

```sh
brew install cmake ninja shaderc boost glfw glm freetype vulkan-loader
```

On Ubuntu (tested on 26.04, ARM64):

```sh
sudo apt install cmake ninja-build clang lld pkg-config glslc \
  libboost-filesystem-dev libglfw3-dev libglm-dev libfreetype-dev \
  libvulkan-dev mesa-vulkan-drivers vulkan-tools vulkan-validationlayers mesa-utils
```

`lld` is needed for ThinLTO in Release builds. `vulkan-tools` (`vulkaninfo`),
`vulkan-validationlayers` and `mesa-utils` (`glxinfo`/`eglinfo`) are optional. See `UbuntuPort.md`.

To also build for x64 (AVX2) on an ARM64 machine, add the amd64 packages through multiarch. Clang
cross-compiles with them, and `qemu-user-binfmt` runs the x64 programs:

```sh
sudo dpkg --add-architecture amd64 && sudo apt update
sudo apt install llvm libc6-dev:amd64 libstdc++-15-dev:amd64 libgcc-15-dev:amd64 \
  libboost-filesystem-dev:amd64 libglfw3-dev:amd64 libfreetype-dev:amd64 libvulkan-dev:amd64
sudo apt install qemu-user-binfmt libgl1-mesa-dri:amd64 mesa-vulkan-drivers:amd64   # to run them
```

`llvm` provides `llvm-strip`, which strips the x64 Debian packages. The libstdc++/libgcc version must
be the one clang uses (`clang -v` shows the selected GCC installation). On an x64 machine the usual
packages are enough.

On Windows (ARM64 and x64) you need Visual Studio 2022 or newer with the *MSVC ARM64 build tools*
and/or the *MSVC x64/x86 build tools*, the *C++ Clang Compiler for Windows* component, CMake 3.24+
and git. Dahlia and its libraries are compiled with clang-cl (the `arm64-windows-clangcl` and
`x64-windows-clangcl` triplets in `cmake/triplets`); x64 code is compiled for CPUs with AVX2
(`/arch:AVX2`). Everything else is set up by the scripts: the libraries are compiled by
[vcpkg](https://vcpkg.io) (a submodule in `Libraries/vcpkg`, manifest in `vcpkg.json`). Install the
LunarG Vulkan SDK (ARM64 and x64, pinned in `Scripts/VulkanSDKVersion.txt`) once, from an
**elevated** PowerShell:

```powershell
.\Scripts\Install-VulkanSDK.ps1
```

## Getting the source

ImGui, SPIRV-Cross and msdfgen are git submodules:

```sh
git clone --recursive https://github.com/KingfisherA/GraphicsEngine.git Dahlia
# or, in an existing clone:
git submodule update --init --recursive
```

## Building

The build is always configured in `./build`:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug   # or Release
cmake --build build
```

In VS Code, the CMake Tools extension uses `./build` automatically (see `.vscode/settings.json`).
The `Scripts/Configure_*` scripts configure the same directory for each platform.

### Windows

Use the `cmake.ps1` wrapper for every CMake command. It enters the Visual Studio developer
environment for the target architecture, sets `VULKAN_SDK` and the vcpkg variables, fetches the
submodules and bootstraps vcpkg, then passes its arguments to CMake. When configuring it adds
`-G Ninja`, clang-cl and the vcpkg toolchain.

```powershell
./cmake.ps1 -S . -B build                                  # Debug, ARM64
./cmake.ps1 -S . -B build "-DCMAKE_BUILD_TYPE=Release"     # or Release
./cmake.ps1 --build ./build
./cmake.ps1 --install ./build                              # to ./install
```

`-Arch x64` builds for x64 (AVX2) instead, and installs to `./install-x64`. `--build` and
`--install` read the architecture from the build folder. On an ARM64 machine the native clang-cl
cross-compiles x64 and the x64 programs run under emulation.

```powershell
./cmake.ps1 -Arch x64 -S . -B build-x64 "-DCMAKE_BUILD_TYPE=Release"
./cmake.ps1 --build ./build-x64
./cmake.ps1 --install ./build-x64                          # to ./install-x64
```

The first configure compiles the vcpkg dependencies, which takes a while. The DLLs that
`DahliaInfo.exe` needs are copied next to it. The Metal backend is never built on Windows.

#### Software rendering (Mesa)

On machines without OpenGL or Vulkan drivers, such as VMs, Mesa's software renderers can run both
backends on the CPU: llvmpipe for OpenGL 4.6 and lavapipe for Vulkan 1.4.

```powershell
.\Scripts\Install-Mesa.ps1                        # ARM64 (-Arch X64 for x64); no admin needed
./cmake.ps1 -S . -B build -DDH_USE_MESA=ON
./cmake.ps1 --build ./build
```

- `Install-Mesa.ps1` installs MSYS2's native Mesa build (the official mesa-dist-win builds have no
  ARM64 binaries) to `C:\Mesa\<arch>`, verifying every package against MSYS2's SHA-256.
- It registers lavapipe as a Vulkan driver for the current user through the `VK_ADD_DRIVER_FILES`
  environment variable, so `--vulkan` works in any new terminal.
- `DH_USE_MESA` copies Mesa's DLLs next to `DahliaInfo.exe`. Its `opengl32.dll` then replaces the
  system one for DahliaInfo only, so OpenGL runs on llvmpipe. Turn the option off again to use the
  GPU driver.
- `Install-Mesa.ps1 -Uninstall` removes Mesa and the Vulkan registration.

Mesa prints `ZINK: failed to choose pdev` while it probes for a GPU before falling back to llvmpipe;
it is harmless.

### Linux

The system packages and the `cmake.sh` wrapper, as on macOS. `cmake.sh` tells macOS from Linux:
on Linux it selects `clang` and `clang++`, and on macOS it adds Homebrew's paths. Plain `cmake`
also gets clang on Linux: `CMakeLists.txt` selects it unless a compiler is given with
`-DCMAKE_<LANG>_COMPILER` (`CC`/`CXX` are ignored), and stops if the compiler isn't Clang.

```sh
./cmake.sh -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug   # or Release
./cmake.sh --build build
./cmake.sh --install build                                  # to ./install
```

A build directory configured with another compiler has to be deleted first.

`--arch x64` builds for x64 (AVX2: `-march=x86-64-v3`, the same baseline as Windows' `/arch:AVX2`)
and installs to `./install-x64`. It uses `cmake/toolchains/linux-x64-clang.cmake`. On an ARM64
machine the native clang cross-compiles, links with lld against the amd64 multiarch libraries (see
[Requirements](#requirements)), and the x64 programs run under qemu. `--build`, `--install` and later
configures read the architecture from the build folder. Without `--arch` the build is for this
machine's architecture, as before.

```sh
./cmake.sh --arch x64 -S . -B build-x64 -G Ninja -DCMAKE_BUILD_TYPE=Release
./cmake.sh --build build-x64
./cmake.sh --install build-x64                              # to ./install-x64
```

An application built against `./install-x64` uses the same toolchain file:
`-DCMAKE_TOOLCHAIN_FILE=<Dahlia>/cmake/toolchains/linux-x64-clang.cmake -DCMAKE_PREFIX_PATH=<Dahlia>/install-x64`.

GLFW runs natively on Wayland (EGL) or on X11 (GLX). To use X11 in a Wayland session, set
`XDG_SESSION_TYPE=x11` and unset `WAYLAND_DISPLAY` (unsetting `WAYLAND_DISPLAY` alone is not enough). Mesa's software renderers need no build
option: `mesa-vulkan-drivers` provides lavapipe, which the Vulkan loader finds on its own (and is
the only device in VMs without a Vulkan driver), and `LIBGL_ALWAYS_SOFTWARE=1` puts OpenGL on
llvmpipe:

```sh
LIBGL_ALWAYS_SOFTWARE=1 ./build/DahliaInfo/DahliaInfo     # OpenGL on llvmpipe
VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.json ./build/DahliaInfo/DahliaInfo --vulkan   # force lavapipe
```

### Installing

`cmake --install build` (`./cmake.ps1 --install ./build` on Windows) installs Dahlia to `./install`
by default (`--prefix <dir>` to change it):

| Path                     | Contents                                                          |
|--------------------------|-------------------------------------------------------------------|
| `bin/`                   | `Dahlia.dll` and `.pdb` (Windows)                                  |
| `lib/`                   | `Dahlia.lib`, `DahliaTools.lib`, `ImGui.lib`; `libDahlia.dylib` on macOS; `libDahlia.so` (a link to `libDahlia.so.0.1`), `libDahliaTools.a`, `libImGui.a` on Linux |
| `include/Dahlia/`        | Engine headers                                                    |
| `include/ImGui/`         | Dear ImGui headers                                                |
| `lib/cmake/Dahlia/`      | CMake package (`DahliaConfig.cmake`)                              |

Debug libraries have a `d` suffix (`Dahliad.dll`, `libDahliad.so`), so Debug and Release can be installed to the
same prefix.

Outputs:

| Path                       | Contents                                |
|----------------------------|-----------------------------------------|
| `build/Dahlia/`            | `libDahlia` (shared), `libDahliaTools`  |
| `build/DahliaInfo/`        | `DahliaInfo` executable                 |
| `build/DahliaInfo/DahliaInfo.app` | macOS app bundle (see below)     |

### Debian packages (Linux)

On Linux, `cmake --build <build> --target package` (or `cpack` in the build directory) makes three
`.deb` packages with CPack (`cmake/DahliaPackaging.cmake`). Make them from a Release build:

```sh
./cmake.sh -B build-release -DCMAKE_BUILD_TYPE=Release
cmake --build build-release --target package
sudo apt install ./build-release/libdahlia_*.deb ./build-release/libdahlia-dev_*.deb
```

The packages' architecture is the build's target, so an x64 build (`./cmake.sh --arch x64 -B
build-x64-release -DCMAKE_BUILD_TYPE=Release`) makes `_amd64.deb` packages, even on ARM64.

| Package         | Contents                                                                 |
|-----------------|--------------------------------------------------------------------------|
| `libdahlia`     | `/usr/lib/libDahlia.so.0.1`, needed to run applications                  |
| `libdahlia-dev` | Headers, static libraries and the CMake package in `/usr`, so `find_package(Dahlia CONFIG)` needs no `CMAKE_PREFIX_PATH` |
| `dahlia-info`   | `/usr/bin/DahliaInfo`                                                    |

The library dependencies are worked out by `dpkg-shlibdeps`. Set `DH_PACKAGE_MAINTAINER` to fill in
the packages' maintainer field.

### AppImages and Flatpaks of applications (Linux)

Dahlia has no AppImage or Flatpak of its own: applications bundle it. `packaging/` has what their
packaging scripts (SCESS's and Space Visualiser's `Scripts/Package_AppImage.sh` and
`Scripts/Build_Flatpak.sh`) share. They expect the repositories side by side (`../Dahlia`).

| File                                       | Use                                                       |
|--------------------------------------------|-----------------------------------------------------------|
| `packaging/flatpak/dahlia.yml`             | flatpak-builder module: Dahlia (Release, no DahliaInfo) with GLFW 3.4 (Wayland and X11), glm and Boost.Filesystem (`deps/`). FreeType, Vulkan and glslc come from the freedesktop runtime and SDK; Clang from the `llvm21` SDK extension |
| `packaging/Containerfile`                  | Ubuntu 24.04 build image for AppImages (glibc 2.39), with the amd64 multiarch libraries on ARM64 for `--arch x64` |
| `packaging/appimage/container.sh`          | Runs a command in that image (podman or docker), building it the first time |
| `packaging/appimage/build-dahlia.sh`       | Builds and installs Dahlia into a staging prefix for the application's build |
| `packaging/appimage/install-dahlia-runtime.sh` | Installs only `libDahlia.so.0.1` (the Runtime component) into an AppDir |
| `packaging/appimage/prepare-appdir.sh`    | Renames the AppDir's desktop file and icon to the application ID (matching its AppStream metadata) and puts the PNG icon at the top level |
| `packaging/appimage/fetch-tools.sh`        | Downloads linuxdeploy and its AppImage and GTK plugins for an architecture |

The x64 packages keep the `-march=x86-64-v3` (AVX2) baseline, so they don't run on CPUs older than
Haswell or Zen. flatpak-builder doesn't cross-compile: on an ARM64 machine an x64 Flatpak is built
entirely under qemu, which is slow.

### Options

| Option              | Default                         | Description                         |
|---------------------|---------------------------------|-------------------------------------|
| `DH_ENABLE_VULKAN`  | `ON` if Vulkan is found         | Build the Vulkan backend            |
| `DH_ENABLE_METAL`   | `ON` on Apple platforms         | Build the Metal backend             |
| `DH_METAL_CPP_DIR`  | `/opt/metal-cpp_macOS26_iOS26-beta` | Location of the metal-cpp headers |
| `DH_BUILD_INFO_APP` | `ON` when Dahlia is the top-level project | Build DahliaInfo          |
| `DH_INSTALL`        | `ON`                            | Generate the install target         |
| `DH_USE_MESA`       | `OFF`                           | Windows: run DahliaInfo's OpenGL on Mesa llvmpipe |
| `DH_MESA_DIR`       | `C:\Mesa\<arch>` (from cmake.ps1) | Windows: Mesa installation        |
| `DH_ENABLE_LTO`     | `ON`                            | Link time optimisation in Release builds (within each library; not across libDahlia's boundary) |
| `DH_NATIVE_CPU`     | `OFF`                           | Release builds use every instruction of this machine's CPU (`-mcpu=native`, e.g. `apple-m4` rather than the default `apple-m1`). The binaries may not run on older CPUs. Ignored when cross-compiling |

For example: `cmake -S . -B build -DDH_ENABLE_VULKAN=OFF`.

NEON needs no option: it is part of the arm64 baseline, so Release (`-O3`) builds auto-vectorise with it already.

### macOS app bundle

```sh
cmake --build build --target DahliaInfoApp
open build/DahliaInfo/DahliaInfo.app
```

This builds `DahliaInfo.app` with the Dahlia icon, a copy of `libDahlia.dylib` in
`Contents/Frameworks`, and an ad-hoc signature. Third-party libraries (GLFW, Boost, etc.) are still
loaded from their installed locations, so the bundle runs on machines that have those libraries
installed.

The icon, `Icons/Dahlia.icns`, is generated from `Icons/Dahlia Icon.svg`. To regenerate it after
editing the SVG, run `Scripts/MakeIcns.sh` (needs Inkscape or `librsvg`).

## Running

```sh
./build/DahliaInfo/DahliaInfo            # OpenGL 4.1 (default)
./build/DahliaInfo/DahliaInfo --vulkan   # Vulkan 1.3
./build/DahliaInfo/DahliaInfo --metal    # Metal
```

`--samples <n>` sets the viewport's MSAA sample count, and `--capture <file.png>` writes the viewport
to a PNG after a few frames and exits.

## Using Dahlia in another project

From an install (see [Installing](#installing)):

```cmake
find_package(Dahlia CONFIG REQUIRED)   # -DCMAKE_PREFIX_PATH=<Dahlia install prefix>
target_link_libraries(MyApp PRIVATE Dahlia::Dahlia Dahlia::ImGui)

# Optional: compile your own shaders to SPIR-V (needs glslc)
dahlia_compile_shaders(MyApp SOURCES shaders/Mesh.vert shaders/Mesh.frag)

# Windows: copy Dahlia.dll next to the executable
if(WIN32)
  add_custom_command(TARGET MyApp POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_RUNTIME_DLLS:MyApp> $<TARGET_FILE_DIR:MyApp>
    COMMAND_EXPAND_LISTS)
endif()
```

Dahlia's public headers use glm and Boost.Filesystem, so `find_package(Dahlia)` also needs to find
those. On Windows, use the same vcpkg packages Dahlia was built with: add
`<Dahlia build>/vcpkg_installed/arm64-windows-clangcl` to `CMAKE_PREFIX_PATH`.

Or as a subdirectory:

```cmake
add_subdirectory(Dahlia)            # builds only the library when Dahlia is not the top-level project
target_link_libraries(MyApp PRIVATE Dahlia::Dahlia)
```

`dahlia_compile_shaders` is documented at the top of `cmake/DahliaShaders.cmake`.

## Repository layout

```
CMakeLists.txt          Top level: options, dependencies, subprojects
cmake/                  CMake helpers (shader compilation, target defaults, app bundle Info.plist)
src/Dahlia/             Engine sources and CMakeLists.txt
src/DahliaInfo/         Demo application and CMakeLists.txt
Shaders/                Engine shaders (Vulkan GLSL, compiled to SPIR-V at build time)
Libraries/              Git submodules (ImGui, SPIRV-Cross, msdfgen, vcpkg) and their build script
Icons/                  Dahlia icon (SVG source and generated .icns)
Scripts/                Configure and helper scripts (Install-VulkanSDK.ps1, Install-Mesa.ps1 for Windows)
cmake.ps1               Windows CMake wrapper (VS environment, vcpkg, Vulkan SDK)
cmake.sh                macOS and Linux CMake wrapper (clang; --arch x64 on Linux)
cmake/toolchains/       Linux x64 (AVX2) clang toolchain
packaging/              Shared Flatpak module and AppImage scripts for applications that bundle Dahlia
vcpkg.json              Windows dependencies (vcpkg manifest)
```

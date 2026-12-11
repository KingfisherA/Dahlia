# Build script for the Dahlia graphics engine
#
#   cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
#   cmake --build build
#
# Outputs: build/Dahlia (libDahlia, libDahliaTools) and build/DahliaInfo (DahliaInfo,
# and DahliaInfo.app on macOS via the DahliaInfoApp target).

# 3.24 for $<LINK_LIBRARY:FRAMEWORK,...>. Newer policies (up to 4.0) are used when available, e.g.
# CMP0156 stops static libraries being repeated on the link line (ld "duplicate libraries" warning).
cmake_minimum_required(VERSION 3.24...4.0)

# ---- Compiler: Clang only -------------------------------------------------------------------------
# Dahlia is compiled with Clang on every platform: AppleClang on macOS, clang-cl on Windows (cmake.ps1
# selects it) and clang on Linux. On Linux clang is selected here, before project(), unless a compiler
# is given with -DCMAKE_<LANG>_COMPILER; CC and CXX in the environment are ignored. Any other
# compiler is an error (below).
if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux" AND NOT CMAKE_TOOLCHAIN_FILE)
  if(NOT DEFINED CMAKE_C_COMPILER)
    find_program(DH_CLANG clang REQUIRED)
    set(CMAKE_C_COMPILER ${DH_CLANG})
  endif()
  if(NOT DEFINED CMAKE_CXX_COMPILER)
    find_program(DH_CLANGXX clang++ REQUIRED)
    set(CMAKE_CXX_COMPILER ${DH_CLANGXX})
  endif()
endif()

project(Dahlia VERSION 0.1.0 LANGUAGES C CXX)
if(APPLE)
  # The Metal backend has Objective-C++ (.mm) sources
  enable_language(OBJCXX)
endif()

# Clang (Clang, AppleClang or clang-cl) for every language
foreach(LANG C CXX)
  if(NOT CMAKE_${LANG}_COMPILER_ID MATCHES "Clang")
    message(FATAL_ERROR "Dahlia must be compiled with Clang, but the ${LANG} compiler is "
                        "${CMAKE_${LANG}_COMPILER_ID} (${CMAKE_${LANG}_COMPILER}). Use ./cmake.sh (macOS, Linux) or "
                        "./cmake.ps1 (Windows), or pass -DCMAKE_C_COMPILER=clang "
                        "-DCMAKE_CXX_COMPILER=clang++. "
                        "If this build directory was configured with another compiler, delete it first.")
  endif()
endforeach()

# ---- Build type -----------------------------------------------------------------------------------
get_property(DH_MULTI_CONFIG GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
set(DH_BUILD_TYPES Debug Release)
if(DH_MULTI_CONFIG)
  set(CMAKE_CONFIGURATION_TYPES ${DH_BUILD_TYPES} CACHE STRING "" FORCE)
else()
  if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
  endif()
  set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS ${DH_BUILD_TYPES})
  if(NOT CMAKE_BUILD_TYPE IN_LIST DH_BUILD_TYPES)
    message(FATAL_ERROR "CMAKE_BUILD_TYPE must be one of: ${DH_BUILD_TYPES} (got '${CMAKE_BUILD_TYPE}')")
  endif()
endif()

# ---- Options --------------------------------------------------------------------------------------
# The demo app is only built by default when Dahlia is the top level project, so another project can
# add_subdirectory(Dahlia) and get just the library.
option(DH_BUILD_INFO_APP "Build the DahliaInfo demo application" ${PROJECT_IS_TOP_LEVEL})

find_package(Vulkan QUIET)
option(DH_ENABLE_VULKAN "Build the Vulkan backend (needs Vulkan 1.3)" ${Vulkan_FOUND})
option(DH_ENABLE_METAL "Build the Metal backend (Apple only)" ${APPLE})
if(APPLE)
  set(DH_METAL_CPP_DIR "/opt/metal-cpp_macOS26_iOS26-beta" CACHE PATH "metal-cpp headers")
endif()
option(DH_INSTALL "Generate the install target (headers, libraries and CMake package)" ON)
if(WIN32)
  # Software rendering for machines without OpenGL/Vulkan drivers (e.g. VMs). Install Mesa with
  # Scripts/Install-Mesa.ps1; cmake.ps1 sets DH_MESA_DIR for the target architecture.
  option(DH_USE_MESA "Run DahliaInfo's OpenGL backend on Mesa llvmpipe (copies Mesa's opengl32.dll)" OFF)
  set(DH_MESA_DIR "$ENV{DH_MESA_DIR}" CACHE PATH "Mesa installation (Scripts/Install-Mesa.ps1)")
  if(DH_USE_MESA AND NOT EXISTS ${DH_MESA_DIR}/bin/opengl32.dll)
    message(FATAL_ERROR "DH_USE_MESA is ON but Mesa was not found in '${DH_MESA_DIR}'. "
                        "Run Scripts/Install-Mesa.ps1 or set DH_MESA_DIR.")
  endif()
endif()

# `cmake --install build` installs to ./install unless a prefix is given
if(PROJECT_IS_TOP_LEVEL AND CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
  set(CMAKE_INSTALL_PREFIX ${PROJECT_SOURCE_DIR}/install CACHE PATH "Install prefix" FORCE)
endif()

if(DH_ENABLE_VULKAN AND NOT Vulkan_FOUND)
  message(FATAL_ERROR "DH_ENABLE_VULKAN is ON but no Vulkan SDK/loader was found")
endif()
if(DH_ENABLE_METAL AND NOT APPLE)
  message(FATAL_ERROR "The Metal backend can only be built on Apple platforms")
endif()

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
# Third party static libraries are linked into the Dahlia shared library
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

list(APPEND CMAKE_MODULE_PATH ${PROJECT_SOURCE_DIR}/cmake)
include(DahliaHelpers)
include(DahliaShaders)

# ---- Dependencies ---------------------------------------------------------------------------------
find_package(Boost CONFIG REQUIRED COMPONENTS filesystem)
find_package(glfw3 CONFIG REQUIRED)
find_package(glm CONFIG REQUIRED)
find_package(OpenGL REQUIRED)
find_package(GLEW CONFIG QUIET)
if(NOT GLEW_FOUND)
  find_package(GLEW REQUIRED)
endif()
# Homebrew's GLEW package links OpenGL.framework by absolute path inside the SDK it was built with.
# That adds the SDK as a non-system -F path (so SDK headers emit warnings) and can mix two SDKs,
# so link the OpenGL found for this build instead.
if(APPLE)
  foreach(GLEW_TARGET GLEW::GLEW GLEW::glew GLEW::glew_s)
    if(TARGET ${GLEW_TARGET})
      set_property(TARGET ${GLEW_TARGET} PROPERTY INTERFACE_LINK_LIBRARIES OpenGL::GL)
    endif()
  endforeach()
endif()
find_package(Freetype CONFIG QUIET)
if(NOT Freetype_FOUND)
  find_package(Freetype REQUIRED)
endif()

# Git submodules: ImGui and SPIRV-Cross
add_subdirectory(Libraries)

# ---- Targets --------------------------------------------------------------------------------------
add_subdirectory(src/Dahlia Dahlia)
if(DH_BUILD_INFO_APP)
  add_subdirectory(src/DahliaInfo DahliaInfo)
endif()

# ---- Install --------------------------------------------------------------------------------------
# Installs the headers, Dahlia (.dll/.lib on Windows, .dylib on macOS), DahliaTools and ImGui, and a
# CMake package so applications can use:
#
#   find_package(Dahlia CONFIG REQUIRED)    # CMAKE_PREFIX_PATH=<prefix>
#   target_link_libraries(MyApp PRIVATE Dahlia::Dahlia)
if(DH_INSTALL)
  include(DahliaInstall)
  # Linux: Debian packages (cmake --build <build> --target package)
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND PROJECT_IS_TOP_LEVEL)
    include(DahliaPackaging)
  endif()
endif()

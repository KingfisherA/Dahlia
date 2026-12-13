# Debian packages for Linux, made by CPack from the install components in DahliaInstall.cmake.
# Included from the top level CMakeLists.txt on Linux only.
#
#   ./cmake.sh -B build-release -DCMAKE_BUILD_TYPE=Release
#   cmake --build build-release --target package     # or: cd build-release && cpack
#
# makes, in build-release:
#
#   libdahlia_<version>_<arch>.deb       /usr/lib/libDahlia.so.<major>.<minor>  (applications need this)
#   libdahlia-dev_<version>_<arch>.deb   headers, static libraries and the CMake package, so
#                                        find_package(Dahlia CONFIG) works with no CMAKE_PREFIX_PATH
#   dahlia-info_<version>_<arch>.deb     /usr/bin/DahliaInfo
#
# Package from a Release build: a Debug build packages libDahliad.so, which Release builds of
# applications don't link against.
#
# The library dependencies (GLFW, FreeType, Boost, Vulkan...) are worked out from the binaries
# by dpkg-shlibdeps. libdahlia also gets a shlibs file, so applications packaged on a machine with
# libdahlia installed depend on it automatically.

if(NOT CMAKE_BUILD_TYPE STREQUAL "Release")
  message(STATUS "Debian packages: this is a ${CMAKE_BUILD_TYPE} build; package from a Release build")
endif()

set(DH_PACKAGE_MAINTAINER "Kingfishera" CACHE STRING
  "Maintainer field of the Debian packages, e.g. \"Name <email>\"")

set(CPACK_GENERATOR DEB)
set(CPACK_PACKAGE_NAME dahlia)
set(CPACK_PACKAGE_VENDOR Kingfishera)
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_PACKAGE_CONTACT "${DH_PACKAGE_MAINTAINER}")
set(CPACK_PACKAGING_INSTALL_PREFIX /usr)
set(CPACK_STRIP_FILES ON)
set(CPACK_PACKAGE_DIRECTORY ${PROJECT_BINARY_DIR})
set(CPACK_INSTALL_DEFAULT_DIRECTORY_PERMISSIONS
  OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)

# One package per component
set(CPACK_DEB_COMPONENT_INSTALL ON)
set(CPACK_COMPONENTS_ALL Runtime Development)
if(TARGET DahliaInfo)
  list(APPEND CPACK_COMPONENTS_ALL Info)
endif()

set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
# The target's Debian architecture, rather than the building machine's (dpkg --print-architecture),
# so a cross build (cmake.sh --arch x64 on ARM64) makes amd64 packages
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$")
  set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE amd64)
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64|ARM64)$")
  set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE arm64)
endif()
set(CPACK_DEBIAN_PACKAGE_RELEASE 1)
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "${DH_PACKAGE_MAINTAINER}")
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
# dahlia-info links libDahlia, which is in libdahlia rather than its own package: let
# dpkg-shlibdeps find it in the build tree
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS_PRIVATE_DIRS ${PROJECT_BINARY_DIR}/Dahlia)
set(CPACK_DEBIAN_PACKAGE_GENERATE_SHLIBS ON)
set(CPACK_DEBIAN_PACKAGE_GENERATE_SHLIBS_POLICY ">=")

set(DH_DEB_VERSION "${PROJECT_VERSION}-${CPACK_DEBIAN_PACKAGE_RELEASE}")

set(CPACK_DEBIAN_RUNTIME_PACKAGE_NAME libdahlia)
set(CPACK_DEBIAN_RUNTIME_PACKAGE_SECTION libs)
# Refresh the dynamic linker cache when libdahlia is installed or removed
file(WRITE ${PROJECT_BINARY_DIR}/CPackDebRuntime/triggers "activate-noawait ldconfig\n")
set(CPACK_DEBIAN_RUNTIME_PACKAGE_CONTROL_EXTRA ${PROJECT_BINARY_DIR}/CPackDebRuntime/triggers)
set(CPACK_DEBIAN_PACKAGE_CONTROL_STRICT_PERMISSION ON)
set(CPACK_DEBIAN_RUNTIME_DESCRIPTION "Dahlia graphics engine: shared library\nThe libDahlia shared library, needed to run applications built with Dahlia.")

set(CPACK_DEBIAN_DEVELOPMENT_PACKAGE_NAME libdahlia-dev)
set(CPACK_DEBIAN_DEVELOPMENT_PACKAGE_SECTION libdevel)
# Dahlia's public headers include glm and Boost.Filesystem, and DahliaShaders.cmake runs glslc
set(CPACK_DEBIAN_DEVELOPMENT_PACKAGE_DEPENDS
  "libdahlia (= ${DH_DEB_VERSION}), libglm-dev, libboost-filesystem-dev")
set(CPACK_DEBIAN_DEVELOPMENT_PACKAGE_RECOMMENDS "glslc")
set(CPACK_DEBIAN_DEVELOPMENT_DESCRIPTION "Dahlia graphics engine: development files\nHeaders, the DahliaTools and Dear ImGui static libraries, and the CMake package\n(find_package(Dahlia CONFIG)) for building applications with Dahlia.")

set(CPACK_DEBIAN_INFO_PACKAGE_NAME dahlia-info)
set(CPACK_DEBIAN_INFO_PACKAGE_SECTION graphics)
set(CPACK_DEBIAN_INFO_PACKAGE_DEPENDS "libdahlia (= ${DH_DEB_VERSION})")
set(CPACK_DEBIAN_INFO_DESCRIPTION "Dahlia graphics engine: DahliaInfo\nShows the graphics device and driver Dahlia runs on (OpenGL or Vulkan) and runs\nthe Vulkan compute self-tests.")

include(CPack)

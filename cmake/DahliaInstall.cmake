# Install rules and CMake package for Dahlia, included from the top level CMakeLists.txt.
#
# <prefix>/
#   bin/                 Dahlia.dll (Dahliad.dll for Debug) and its .pdb          (Windows)
#   lib/                 Dahlia.lib, DahliaTools.lib, ImGui.lib (d suffix for Debug),
#                        libDahlia.dylib on macOS; libDahlia.so, libDahliaTools.a, libImGui.a on Linux
#   include/Dahlia/      Engine headers (backend implementation headers are not installed)
#   include/ImGui/       Dear ImGui headers (<ImGui/imgui.h> and <imgui.h> both work)
#   lib/cmake/Dahlia/    DahliaConfig.cmake, DahliaTargets*.cmake, DahliaShaders.cmake
#
# On Linux, libDahlia.so is versioned (libDahlia.so.0.1 -> libDahlia.so.0.1.0); libDahlia.so is the
# link-time name.
#
# Each rule belongs to a component, which the Linux packages (DahliaPackaging.cmake) are made from:
#
#   Runtime       libDahlia shared library                       -> libdahlia
#   Development   headers, static libraries, CMake package       -> libdahlia-dev
#   Info          DahliaInfo (Linux only, not installed by cmake --install unless asked for with
#                 --component Info)                              -> dahlia-info
#
# Debug and Release can be installed to the same prefix. Applications use:
#
#   find_package(Dahlia CONFIG REQUIRED)
#   target_link_libraries(MyApp PRIVATE Dahlia::Dahlia)
#
# Dahlia's public headers use glm and Boost.Filesystem, so those must also be findable (on Windows,
# add <build>/vcpkg_installed/<triplet> to CMAKE_PREFIX_PATH or use the vcpkg toolchain).

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

set(DH_INSTALL_CMAKEDIR ${CMAKE_INSTALL_LIBDIR}/cmake/Dahlia)

install(TARGETS Dahlia DahliaTools ImGui
  EXPORT DahliaTargets
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT Runtime
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT Runtime NAMELINK_COMPONENT Development
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT Development
)
if(MSVC)
  install(FILES $<TARGET_PDB_FILE:Dahlia> DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT Runtime OPTIONAL)
endif()

# Engine headers. The backend implementation headers need the backend SDKs and are not part of the
# public API, so they are left out. GUI/ImSpinner.h is unused and does not compile against the
# current ImGui (ImFont::FindGlyph moved to ImFontBaked in 1.92), so it is not installed either.
install(DIRECTORY ${PROJECT_SOURCE_DIR}/src/Dahlia/
  DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/Dahlia
  COMPONENT Development
  FILES_MATCHING PATTERN "*.h"
  REGEX "/Platform/(Metal|OpenGL|Vulkan|GLFW)(/.*)?$" EXCLUDE
  PATTERN "ImSpinner.h" EXCLUDE
)

# Dear ImGui core headers
set(DH_IMGUI_DIR ${PROJECT_SOURCE_DIR}/Libraries/ImGui)
install(FILES
  ${DH_IMGUI_DIR}/imgui.h
  ${DH_IMGUI_DIR}/imconfig.h
  ${DH_IMGUI_DIR}/imgui_internal.h
  ${DH_IMGUI_DIR}/imstb_rectpack.h
  ${DH_IMGUI_DIR}/imstb_textedit.h
  ${DH_IMGUI_DIR}/imstb_truetype.h
  DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/ImGui
  COMPONENT Development
)

# CMake package
install(EXPORT DahliaTargets
  NAMESPACE Dahlia::
  DESTINATION ${DH_INSTALL_CMAKEDIR}
  COMPONENT Development
)
configure_package_config_file(
  ${PROJECT_SOURCE_DIR}/cmake/DahliaConfig.cmake.in
  ${PROJECT_BINARY_DIR}/DahliaConfig.cmake
  INSTALL_DESTINATION ${DH_INSTALL_CMAKEDIR}
)
write_basic_package_version_file(
  ${PROJECT_BINARY_DIR}/DahliaConfigVersion.cmake
  VERSION ${PROJECT_VERSION}
  # 0.x: minor versions may break compatibility
  COMPATIBILITY SameMinorVersion
)
install(FILES
  ${PROJECT_BINARY_DIR}/DahliaConfig.cmake
  ${PROJECT_BINARY_DIR}/DahliaConfigVersion.cmake
  ${PROJECT_SOURCE_DIR}/cmake/DahliaShaders.cmake
  DESTINATION ${DH_INSTALL_CMAKEDIR}
  COMPONENT Development
)

# DahliaInfo, for the dahlia-info package. EXCLUDE_FROM_ALL keeps it out of a plain cmake --install,
# so <prefix> stays a library install as on the other platforms.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND TARGET DahliaInfo)
  install(TARGETS DahliaInfo
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT Info EXCLUDE_FROM_ALL
  )
endif()

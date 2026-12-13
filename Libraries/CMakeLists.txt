# Third party libraries vendored as git submodules

foreach(FILE ImGui/imgui.h SPIRV-Cross/CMakeLists.txt msdfgen/CMakeLists.txt)
  if(NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/${FILE})
    message(FATAL_ERROR
      "Libraries/${FILE} is missing. Run: git submodule update --init --recursive")
  endif()
endforeach()

# ---- Dear ImGui (docking branch) ------------------------------------------------------------------
# Only the core; the platform/renderer backends are compiled into Dahlia (src/Dahlia/GUI/ImGuiBuild*).
set(IMGUI_DIR ${CMAKE_CURRENT_SOURCE_DIR}/ImGui)
add_library(ImGui STATIC
  ${IMGUI_DIR}/imgui.cpp
  ${IMGUI_DIR}/imgui_demo.cpp
  ${IMGUI_DIR}/imgui_draw.cpp
  ${IMGUI_DIR}/imgui_tables.cpp
  ${IMGUI_DIR}/imgui_widgets.cpp
)
# <ImGui/imgui.h> for Dahlia code, "imgui.h" / "backends/..." for ImGui's own sources. When installed,
# the headers are in <prefix>/include/ImGui.
target_include_directories(ImGui PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
  $<BUILD_INTERFACE:${IMGUI_DIR}>
  $<INSTALL_INTERFACE:include>
  $<INSTALL_INTERFACE:include/ImGui>
)
set_target_properties(ImGui PROPERTIES DEBUG_POSTFIX d)
dahlia_target_defaults(ImGui)
add_library(Dahlia::ImGui ALIAS ImGui)

# ---- SPIRV-Cross ----------------------------------------------------------------------------------
# Translates SPIR-V shaders to GLSL 410 (OpenGL) and MSL (Metal) at runtime. MSL is only built with
# the Metal backend.
set(SPIRV_CROSS_CLI OFF CACHE BOOL "" FORCE)
set(SPIRV_CROSS_ENABLE_TESTS OFF CACHE BOOL "" FORCE)
set(SPIRV_CROSS_ENABLE_GLSL ON CACHE BOOL "" FORCE)
set(SPIRV_CROSS_ENABLE_MSL ${DH_ENABLE_METAL} CACHE BOOL "" FORCE)
set(SPIRV_CROSS_ENABLE_HLSL OFF CACHE BOOL "" FORCE)
set(SPIRV_CROSS_ENABLE_CPP OFF CACHE BOOL "" FORCE)
set(SPIRV_CROSS_ENABLE_REFLECT OFF CACHE BOOL "" FORCE)
set(SPIRV_CROSS_ENABLE_C_API OFF CACHE BOOL "" FORCE)
set(SPIRV_CROSS_ENABLE_UTIL OFF CACHE BOOL "" FORCE)
set(SPIRV_CROSS_SHARED OFF CACHE BOOL "" FORCE)
set(SPIRV_CROSS_STATIC ON CACHE BOOL "" FORCE)
set(SPIRV_CROSS_SKIP_INSTALL ON CACHE BOOL "" FORCE)
add_subdirectory(SPIRV-Cross EXCLUDE_FROM_ALL)

# ---- msdfgen --------------------------------------------------------------------------------------
# Multi-channel signed distance field glyphs for text (GUI/Text.cpp). Only the dependency free core
# is built; glyph outlines come from Dahlia's own FreeType.
set(MSDFGEN_CORE_ONLY ON CACHE BOOL "" FORCE)
set(MSDFGEN_BUILD_STANDALONE OFF CACHE BOOL "" FORCE)
set(MSDFGEN_USE_VCPKG OFF CACHE BOOL "" FORCE)
set(MSDFGEN_USE_SKIA OFF CACHE BOOL "" FORCE)
set(MSDFGEN_USE_OPENMP OFF CACHE BOOL "" FORCE)
set(MSDFGEN_INSTALL OFF CACHE BOOL "" FORCE)
# Match the shared MSVC runtime the rest of Dahlia uses
set(MSDFGEN_DYNAMIC_RUNTIME ON CACHE BOOL "" FORCE)
add_subdirectory(msdfgen EXCLUDE_FROM_ALL)
# Its image writers use fopen, which the Windows CRT deprecates in favour of fopen_s
if(WIN32)
  target_compile_definitions(msdfgen-core PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

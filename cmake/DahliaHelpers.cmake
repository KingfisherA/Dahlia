# Settings shared by every Dahlia target.
#
#   dahlia_target_defaults(<target>)
#
# C++20 without extensions, the shared MSVC runtime, CONFIG_DEBUG / CONFIG_RELEASE defines and, with
# MSVC, standard conformance flags and lean <windows.h> defines.
# Optimisation and debug-info flags come from CMake's per-configuration defaults, plus in Release:
#
#   DH_ENABLE_LTO   link time optimisation (ThinLTO with Clang) within each library/executable.
#                   It cannot inline across the libDahlia shared library boundary.
#   DH_NATIVE_CPU   tune for and use every instruction of the building machine's CPU
#                   (-mcpu=native, e.g. apple-m4 rather than the default apple-m1). OFF by default
#                   as the binaries then may not run on older CPUs. NEON is used either way: it is
#                   part of the arm64 baseline.
option(DH_ENABLE_LTO "Link time optimisation in Release builds" ON)
option(DH_NATIVE_CPU "Optimise Release builds for this machine's CPU (binaries may not run on older CPUs)" OFF)

if(DH_ENABLE_LTO)
  include(CheckIPOSupported)
  check_ipo_supported(RESULT DH_LTO_SUPPORTED OUTPUT DH_LTO_ERROR LANGUAGES C CXX)
  if(NOT DH_LTO_SUPPORTED)
    message(WARNING "Dahlia: link time optimisation is not supported here: ${DH_LTO_ERROR}")
  endif()
endif()

# -mcpu/-march=native describe the building machine, which is not the target when cross-compiling
# (cmake.sh --arch x64 on an ARM64 machine)
if(DH_NATIVE_CPU AND NOT CMAKE_SYSTEM_PROCESSOR STREQUAL CMAKE_HOST_SYSTEM_PROCESSOR)
  message(WARNING "Dahlia: DH_NATIVE_CPU is ignored when building for ${CMAKE_SYSTEM_PROCESSOR} on "
                  "${CMAKE_HOST_SYSTEM_PROCESSOR}")
  set(DH_NATIVE_CPU OFF)
endif()

# arm64 compilers take -mcpu=native, x86 ones -march=native
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64|ARM64)$" OR CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
  set(DH_NATIVE_CPU_FLAG -mcpu=native)
else()
  set(DH_NATIVE_CPU_FLAG -march=native)
endif()

function(dahlia_target_defaults TARGET)
  set_target_properties(${TARGET} PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
    OBJCXX_STANDARD 20
    OBJCXX_STANDARD_REQUIRED ON
    OBJCXX_EXTENSIONS OFF
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
  )
  target_compile_definitions(${TARGET} PRIVATE
    $<$<CONFIG:Debug>:CONFIG_DEBUG>
    $<$<CONFIG:Release>:CONFIG_RELEASE>
  )
  if(MSVC)
    # UTF-8 sources, a correct __cplusplus and the standard conforming preprocessor (clang-cl's
    # always conforms and warns that /Zc:preprocessor is unused, so only MSVC itself is given it)
    target_compile_options(${TARGET} PRIVATE
      $<$<COMPILE_LANGUAGE:C,CXX>:/utf-8>
      "$<$<COMPILE_LANGUAGE:CXX>:/Zc:__cplusplus;/permissive->"
      "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/Zc:preprocessor>"
      # C4251/C4275: exported classes have STL members and bases. Dahlia and its applications use
      # the same compiler and runtime, so this is safe.
      "$<$<COMPILE_LANGUAGE:CXX>:/wd4251;/wd4275>"
    )
    target_compile_definitions(${TARGET} PRIVATE
      NOMINMAX
      WIN32_LEAN_AND_MEAN
      _CRT_SECURE_NO_WARNINGS
    )
  endif()
  if(DH_ENABLE_LTO AND DH_LTO_SUPPORTED)
    set_target_properties(${TARGET} PROPERTIES INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
  endif()
  if(DH_NATIVE_CPU)
    target_compile_options(${TARGET} PRIVATE
      $<$<AND:$<CONFIG:Release>,$<COMPILE_LANG_AND_ID:CXX,Clang,AppleClang,GNU>>:${DH_NATIVE_CPU_FLAG}>
      $<$<AND:$<CONFIG:Release>,$<COMPILE_LANG_AND_ID:C,Clang,AppleClang,GNU>>:${DH_NATIVE_CPU_FLAG}>
      $<$<AND:$<CONFIG:Release>,$<COMPILE_LANG_AND_ID:OBJCXX,Clang,AppleClang>>:${DH_NATIVE_CPU_FLAG}>
    )
  endif()
endfunction()

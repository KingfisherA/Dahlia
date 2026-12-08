# Settings shared by every Dahlia target.
#
#   dahlia_target_defaults(<target>)
#
# C++20 without extensions, the shared MSVC runtime, CONFIG_DEBUG / CONFIG_RELEASE defines and, with
# MSVC, standard conformance flags and lean <windows.h> defines.
# Optimisation and debug-info flags come from CMake's per-configuration defaults.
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
    # UTF-8 sources, a correct __cplusplus and the standard conforming preprocessor
    target_compile_options(${TARGET} PRIVATE
      $<$<COMPILE_LANGUAGE:C,CXX>:/utf-8>
      "$<$<COMPILE_LANGUAGE:CXX>:/Zc:__cplusplus;/Zc:preprocessor;/permissive->"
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
endfunction()

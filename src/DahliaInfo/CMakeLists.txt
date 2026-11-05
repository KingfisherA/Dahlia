# DahliaInfo demo application, built into build/DahliaInfo

#   dahlia_add_info_executable(<target> [add_executable options and extra sources...])
function(dahlia_add_info_executable TARGET)
  add_executable(${TARGET} ${ARGN}
    Application.cpp
    Application.h
  )
  target_include_directories(${TARGET} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(${TARGET} PRIVATE
    Dahlia
    ImGui
    DahliaTools
  )
  dahlia_target_defaults(${TARGET})
endfunction()

# ---- DahliaInfo -----------------------------------------------------------------------------------
dahlia_add_info_executable(DahliaInfo)

if(WIN32)
  # Windows has no rpath: put Dahlia.dll (and any other runtime DLLs) next to the executable
  add_custom_command(TARGET DahliaInfo POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_RUNTIME_DLLS:DahliaInfo> $<TARGET_FILE_DIR:DahliaInfo>
    COMMAND_EXPAND_LISTS
  )
endif()

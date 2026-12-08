# DahliaInfo demo application, built into build/DahliaInfo
#
#   DahliaInfo      plain executable (default build)
#   DahliaInfoApp   macOS only: DahliaInfo.app with the Dahlia icon and libDahlia embedded
#                   (cmake --build build --target DahliaInfoApp)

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
  # Compute self-test shaders (Vulkan/Metal only), #included by Application.cpp
  dahlia_compile_shaders(${TARGET} SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/FillBuffer.comp
    ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/WriteImages.comp
    ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/ReadImages.comp)
endfunction()

# ---- DahliaInfo -----------------------------------------------------------------------------------
dahlia_add_info_executable(DahliaInfo)

if(WIN32)
  # Windows has no rpath: put Dahlia.dll (and any other runtime DLLs) next to the executable. This
  # runs on every build, not POST_BUILD: when only Dahlia.dll's code changes, DahliaInfo is not
  # relinked and a POST_BUILD copy would leave the old DLL in place.
  #
  # With DH_USE_MESA, Mesa's DLLs are copied too. Its opengl32.dll then replaces the system one, so
  # OpenGL runs on Mesa (llvmpipe). Without it, a previously copied opengl32.dll is removed.
  set(DH_INFO_MESA_DLLS)
  if(DH_USE_MESA)
    file(GLOB DH_INFO_MESA_DLLS ${DH_MESA_DIR}/bin/*.dll)
    # Keep the system Vulkan loader; lavapipe is found through VK_ADD_DRIVER_FILES
    list(FILTER DH_INFO_MESA_DLLS EXCLUDE REGEX "/vulkan-1\\.dll$")
    set(DH_INFO_REMOVE_MESA_GL ${CMAKE_COMMAND} -E true)
  else()
    set(DH_INFO_REMOVE_MESA_GL ${CMAKE_COMMAND} -E rm -f $<TARGET_FILE_DIR:DahliaInfo>/opengl32.dll)
  endif()
  add_custom_target(DahliaInfoRuntimeDlls ALL
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_RUNTIME_DLLS:DahliaInfo> ${DH_INFO_MESA_DLLS} $<TARGET_FILE_DIR:DahliaInfo>
    COMMAND ${DH_INFO_REMOVE_MESA_GL}
    COMMENT "Copying DahliaInfo's runtime DLLs"
    COMMAND_EXPAND_LISTS
    VERBATIM
  )
  add_dependencies(DahliaInfoRuntimeDlls DahliaInfo)
endif()

# ---- DahliaInfo.app -------------------------------------------------------------------------------
if(APPLE)
  set(DH_INFO_ICON ${PROJECT_SOURCE_DIR}/Icons/Dahlia.icns)
  set_source_files_properties(${DH_INFO_ICON} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)

  dahlia_add_info_executable(DahliaInfoApp MACOSX_BUNDLE EXCLUDE_FROM_ALL ${DH_INFO_ICON})
  set_target_properties(DahliaInfoApp PROPERTIES
    OUTPUT_NAME DahliaInfo
    MACOSX_BUNDLE_INFO_PLIST ${PROJECT_SOURCE_DIR}/cmake/DahliaInfo.plist.in
    MACOSX_BUNDLE_BUNDLE_NAME DahliaInfo
    MACOSX_BUNDLE_GUI_IDENTIFIER com.kingfishera.DahliaInfo
    MACOSX_BUNDLE_ICON_FILE Dahlia.icns
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    # Load libDahlia from the bundle's Frameworks folder rather than the build tree
    BUILD_WITH_INSTALL_RPATH ON
    INSTALL_RPATH @executable_path/../Frameworks
  )

  set(DH_BUNDLE_FRAMEWORKS $<TARGET_BUNDLE_CONTENT_DIR:DahliaInfoApp>/Frameworks)
  add_custom_command(TARGET DahliaInfoApp POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory ${DH_BUNDLE_FRAMEWORKS}
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:Dahlia> ${DH_BUNDLE_FRAMEWORKS}
    # Ad-hoc sign the bundle so its contents (Info.plist, icon, embedded dylib) are sealed
    COMMAND codesign --force --sign - $<TARGET_BUNDLE_DIR:DahliaInfoApp>
    VERBATIM
  )
endif()

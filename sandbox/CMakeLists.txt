add_executable(DevibeSandbox main.cpp editor.cpp editor.h code_viewer.cpp code_viewer.h os_open.cpp os_open.h input_panel.cpp input_panel.h view_axes.cpp view_axes.h splash.cpp splash.h)
target_link_libraries(DevibeSandbox PRIVATE devibe_runtime)
devibe_set_warnings(DevibeSandbox)
devibe_setup_executable(DevibeSandbox)
set_target_properties(DevibeSandbox PROPERTIES
  FOLDER "Apps"
  VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
if(MSVC)
  set_property(DIRECTORY ${CMAKE_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT DevibeSandbox)
endif()

if(WIN32)
  # No black console window: a normal Windows program (main() stays the entry point).
  # Output still reaches a pipe (tests, scripts); otherwise it goes to logs/devibe.log.
  set_target_properties(DevibeSandbox PROPERTIES WIN32_EXECUTABLE TRUE)
  if(MSVC)
    target_link_options(DevibeSandbox PRIVATE /ENTRY:mainCRTStartup)
  endif()

  # The .exe icon comes from branding/icon.png (replace that picture to change it).
  add_executable(devibe_png2ico ${PROJECT_SOURCE_DIR}/tools/png2ico.cpp)
  set_target_properties(devibe_png2ico PROPERTIES FOLDER "Tools")
  set(DEVIBE_ICON_PNG ${PROJECT_SOURCE_DIR}/branding/icon.png)
  set(DEVIBE_ICON_ICO ${CMAKE_CURRENT_BINARY_DIR}/devibe_icon.ico)
  add_custom_command(OUTPUT ${DEVIBE_ICON_ICO}
                     COMMAND devibe_png2ico ${DEVIBE_ICON_PNG} ${DEVIBE_ICON_ICO}
                     DEPENDS devibe_png2ico ${DEVIBE_ICON_PNG}
                     COMMENT "Icon from branding/icon.png")
  file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/devibe_icon.rc "1 ICON \"${DEVIBE_ICON_ICO}\"\n")
  set_source_files_properties(${CMAKE_CURRENT_BINARY_DIR}/devibe_icon.rc PROPERTIES OBJECT_DEPENDS ${DEVIBE_ICON_ICO})
  target_sources(DevibeSandbox PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/devibe_icon.rc)
endif()

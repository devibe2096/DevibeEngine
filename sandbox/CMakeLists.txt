add_executable(DevibeSandbox main.cpp editor.cpp editor.h editor_shell.cpp code_viewer.cpp code_viewer.h os_open.cpp os_open.h input_panel.cpp input_panel.h view_axes.cpp view_axes.h gizmo.cpp gizmo.h splash.cpp splash.h project_browser.cpp project_browser.h fast_scene_panel.cpp fast_scene_panel.h filesystem_panel.cpp filesystem_panel.h console.cpp console.h scene_dock.cpp inspector.cpp view_nav.cpp console_nodes.cpp view_2d.cpp modules.cpp modules.h module_editors.h collision_editor.cpp particles_editor.cpp sequencer_editor.cpp material_editor.cpp state_tree_panel.cpp)
target_link_libraries(DevibeSandbox PRIVATE devibe_runtime devibe_imguizmo)
devibe_set_warnings(DevibeSandbox)
devibe_link_modules(DevibeSandbox)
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

if(APPLE)
  # A macOS app bundle (DevibeSandbox.app), so the Dock shows the icon from branding/icon.png.
  # The .icns is made with sips + iconutil, which come with macOS.
  set(DEVIBE_ICONSET ${CMAKE_CURRENT_BINARY_DIR}/devibe.iconset)
  set(DEVIBE_ICNS ${CMAKE_CURRENT_BINARY_DIR}/devibe.icns)
  set(DEVIBE_ICON_PNG ${PROJECT_SOURCE_DIR}/branding/icon.png)
  set(icon_steps)
  foreach(size 16 32 128 256)
    math(EXPR double "${size} * 2")
    list(APPEND icon_steps
         COMMAND sips -z ${size} ${size} ${DEVIBE_ICON_PNG} --out ${DEVIBE_ICONSET}/icon_${size}x${size}.png
         COMMAND sips -z ${double} ${double} ${DEVIBE_ICON_PNG} --out ${DEVIBE_ICONSET}/icon_${size}x${size}@2x.png)
  endforeach()
  add_custom_command(OUTPUT ${DEVIBE_ICNS}
                     COMMAND ${CMAKE_COMMAND} -E make_directory ${DEVIBE_ICONSET}
                     ${icon_steps}
                     COMMAND iconutil -c icns ${DEVIBE_ICONSET} -o ${DEVIBE_ICNS}
                     DEPENDS ${DEVIBE_ICON_PNG}
                     COMMENT "Icon from branding/icon.png"
                     VERBATIM)
  target_sources(DevibeSandbox PRIVATE ${DEVIBE_ICNS})
  set_source_files_properties(${DEVIBE_ICNS} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
  set_target_properties(DevibeSandbox PROPERTIES
    MACOSX_BUNDLE TRUE
    MACOSX_BUNDLE_BUNDLE_NAME "Devibe Engine"
    MACOSX_BUNDLE_GUI_IDENTIFIER "dev.devibe.engine"
    MACOSX_BUNDLE_ICON_FILE devibe.icns)
endif()

# Packaging: the export window and running as a packaged game (docs/packaging.md).
include(${CMAKE_CURRENT_SOURCE_DIR}/packaging/packaging.cmake)

add_executable(DevibeSandbox main.cpp editor.cpp editor.h code_viewer.cpp code_viewer.h os_open.cpp os_open.h input_panel.cpp input_panel.h view_axes.cpp view_axes.h)
target_link_libraries(DevibeSandbox PRIVATE devibe_runtime)
devibe_set_warnings(DevibeSandbox)
devibe_setup_executable(DevibeSandbox)
set_target_properties(DevibeSandbox PROPERTIES
  FOLDER "Apps"
  VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
if(MSVC)
  set_property(DIRECTORY ${CMAKE_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT DevibeSandbox)
endif()

add_executable(DevibeSandbox main.cpp)
target_link_libraries(DevibeSandbox PRIVATE devibe_runtime)
devibe_set_warnings(DevibeSandbox)
devibe_setup_executable(DevibeSandbox)
set_target_properties(DevibeSandbox PROPERTIES
  FOLDER "Apps"
  VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
if(MSVC)
  set_property(DIRECTORY ${CMAKE_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT DevibeSandbox)
endif()

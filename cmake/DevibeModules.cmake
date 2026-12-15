# Feature modules: each is a static library devibe_mod_<name> that the core does not know about.
#
#   devibe_module(NAME ui DESCRIPTION "..." SOURCES src/a.cpp DEPENDS other_module)
#
# makes the option DEVIBE_MODULE_<NAME> (ON by default). When it is OFF the library is not built,
# nothing links it, and code that uses it checks `#if DEVIBE_MODULE_<NAME>` (defined PUBLIC to 1
# by the library, so only targets that link it see it). The list of built modules is in the
# global property DEVIBE_MODULES. See docs/modules.md.

set_property(GLOBAL PROPERTY DEVIBE_MODULES "")

function(devibe_module)
  cmake_parse_arguments(M "" "NAME;DESCRIPTION" "SOURCES;DEPENDS" ${ARGN})
  string(TOUPPER "${M_NAME}" upper)
  option(DEVIBE_MODULE_${upper} "Module ${M_NAME}: ${M_DESCRIPTION}" ON)
  if(NOT DEVIBE_MODULE_${upper})
    message(STATUS "Devibe module ${M_NAME}: OFF")
    return()
  endif()
  foreach(dep IN LISTS M_DEPENDS)
    string(TOUPPER "${dep}" dep_upper)
    if(NOT DEVIBE_MODULE_${dep_upper})
      message(FATAL_ERROR "Module ${M_NAME} needs module ${dep} (turn DEVIBE_MODULE_${dep_upper} ON or ${M_NAME} OFF)")
    endif()
  endforeach()
  set(target devibe_mod_${M_NAME})
  add_library(${target} STATIC ${M_SOURCES})
  target_include_directories(${target} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
  target_link_libraries(${target} PUBLIC devibe_core)
  foreach(dep IN LISTS M_DEPENDS)
    target_link_libraries(${target} PUBLIC devibe_mod_${dep})
  endforeach()
  target_compile_definitions(${target} PUBLIC DEVIBE_MODULE_${upper}=1)
  set_target_properties(${target} PROPERTIES FOLDER "Engine/Modules")
  devibe_set_warnings(${target})
  set_property(GLOBAL APPEND PROPERTY DEVIBE_MODULES ${M_NAME})
  message(STATUS "Devibe module ${M_NAME}: ON")
endfunction()

# Links every built module into `target`.
function(devibe_link_modules target)
  get_property(mods GLOBAL PROPERTY DEVIBE_MODULES)
  foreach(m IN LISTS mods)
    target_link_libraries(${target} PRIVATE devibe_mod_${m})
  endforeach()
endfunction()

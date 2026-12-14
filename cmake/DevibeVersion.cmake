# Writes devibe_version.h with the engine version: MAJOR.MINOR from project(), BUILD = number of
# commits (so it goes up by itself with every commit), "-dev" while there are uncommitted changes.
# Runs on every build; the header is only rewritten when the version changed (no needless rebuild).
#   cmake -DSRC=<source dir> -DOUT=<header> -DMAJOR=0 -DMINOR=1 -P DevibeVersion.cmake
set(build 0)
set(hash "")
set(dirty "")
find_package(Git QUIET)
if(GIT_FOUND)
  execute_process(COMMAND ${GIT_EXECUTABLE} rev-list --count HEAD WORKING_DIRECTORY ${SRC}
                  OUTPUT_VARIABLE build OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE r1 ERROR_QUIET)
  execute_process(COMMAND ${GIT_EXECUTABLE} rev-parse --short HEAD WORKING_DIRECTORY ${SRC}
                  OUTPUT_VARIABLE hash OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  execute_process(COMMAND ${GIT_EXECUTABLE} status --porcelain --untracked-files=no -- engine sandbox
                  WORKING_DIRECTORY ${SRC} OUTPUT_VARIABLE changes ERROR_QUIET)
  if(NOT r1 EQUAL 0)
    set(build 0)
  endif()
  if(changes)
    set(dirty "-dev")
  endif()
endif()
set(text "#pragma once
// Made by cmake/DevibeVersion.cmake on every build. Do not edit.
#define DEVIBE_VERSION_MAJOR ${MAJOR}
#define DEVIBE_VERSION_MINOR ${MINOR}
#define DEVIBE_VERSION_BUILD ${build}
#define DEVIBE_VERSION \"${MAJOR}.${MINOR}.${build}${dirty}\"
#define DEVIBE_VERSION_COMMIT \"${hash}\"
")
if(EXISTS ${OUT})
  file(READ ${OUT} old)
endif()
if(NOT old STREQUAL text)
  file(WRITE ${OUT} "${text}")
endif()

cmake_minimum_required(VERSION 3.25)

project(DevibeEngine VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

# All executables (sandbox, tests) go to one folder: build/<preset>/bin/<Config>/
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

option(DEVIBE_ENABLE_ASAN "Build with AddressSanitizer (memory bug detection)" OFF)
option(DEVIBE_BUILD_TESTS "Build automated tests" ON)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(DevibeSanitizers)   # must come before dependencies so they get instrumented too
include(DevibeWarnings)
include(DevibeDependencies)
include(DevibeModules)

add_subdirectory(engine)
add_subdirectory(engine/modules)
add_subdirectory(engine/packaging)
add_subdirectory(sandbox)

if(DEVIBE_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
  add_subdirectory(tests/packaging)
endif()

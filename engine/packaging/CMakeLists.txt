# devibe_packaging: turns a game project into a build people can download (docs/packaging.md).
# No window or GPU needed, so the tests can run it anywhere. Kept apart from devibe_core:
# only the editor links it, a packaged game does not need it.
add_library(devibe_packaging STATIC
  src/settings.cpp
  src/zip.cpp
  src/icon.cpp
  src/exe_resources.cpp
  src/pe_imports.cpp
  src/process.cpp
  src/steam.cpp
  src/installer.cpp
  src/packager.cpp)
target_include_directories(devibe_packaging PUBLIC include)
target_link_libraries(devibe_packaging PUBLIC devibe_core PRIVATE stb nlohmann_json::nlohmann_json)
if(WIN32)
  target_link_libraries(devibe_packaging PRIVATE version)  # reading version info back (checks, tests)
endif()
devibe_set_warnings(devibe_packaging)
set_target_properties(devibe_packaging PROPERTIES FOLDER "Engine")

# Packaging in the editor (docs/packaging.md): the export window, the console commands, and the
# part that lets the engine's program run as a packaged game. Included at the end of
# sandbox/CMakeLists.txt, so the list of editor sources there stays as it is.

target_sources(DevibeSandbox PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/package_panel.cpp
  ${CMAKE_CURRENT_LIST_DIR}/package_panel.h
  ${CMAKE_CURRENT_LIST_DIR}/console_package.cpp
  ${CMAKE_CURRENT_LIST_DIR}/console_package.h
  ${CMAKE_CURRENT_LIST_DIR}/player.cpp
  ${CMAKE_CURRENT_LIST_DIR}/player.h)
target_link_libraries(DevibeSandbox PRIVATE devibe_packaging)

# ---- what an export takes from next to the editor's exe ----
set(DEVIBE_PACKAGE_FILES_DIR $<TARGET_FILE_DIR:DevibeSandbox>)

# The engine's own picture, for games that set no icon.
add_custom_command(TARGET DevibeSandbox POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
          ${PROJECT_SOURCE_DIR}/branding/icon.png ${DEVIBE_PACKAGE_FILES_DIR}/engine_icon.png
  VERBATIM)

# The license texts of the libraries the engine is built from. Their licenses ask that the text
# travels with every copy of the program, so each packaged game gets a licenses/ folder.
set(license_steps)
foreach(entry
    "glfw|LICENSE.md|GLFW"
    "glm|copying.txt|GLM"
    "imgui|LICENSE.txt|Dear_ImGui"
    "imguizmo|LICENSE|ImGuizmo"
    "json|LICENSE.MIT|nlohmann_json"
    "stb|LICENSE|stb"
    "SDL3|LICENSE.txt|SDL3"
    "miniaudio|LICENSE|miniaudio")
  string(REPLACE "|" ";" parts "${entry}")
  list(GET parts 0 dep)
  list(GET parts 1 file)
  list(GET parts 2 name)
  unset(dep_dir)
  FetchContent_GetProperties(${dep} SOURCE_DIR dep_dir)
  if(dep_dir AND EXISTS "${dep_dir}/${file}")
    list(APPEND license_steps
         COMMAND ${CMAKE_COMMAND} -E copy_if_different "${dep_dir}/${file}" "${DEVIBE_PACKAGE_FILES_DIR}/licenses/${name}.txt")
  endif()
endforeach()
if(license_steps)
  add_custom_command(TARGET DevibeSandbox POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory ${DEVIBE_PACKAGE_FILES_DIR}/licenses
    ${license_steps}
    VERBATIM)
endif()

if(WIN32)
  # The Visual C++ runtime DLLs a Release build needs (Microsoft allows shipping them next to the
  # exe). The export copies the ones the game really uses, so players need to install nothing.
  set(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS_SKIP TRUE)
  set(CMAKE_INSTALL_UCRT_LIBRARIES FALSE)
  include(InstallRequiredSystemLibraries)
  if(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS)
    add_custom_command(TARGET DevibeSandbox POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E make_directory ${DEVIBE_PACKAGE_FILES_DIR}/redist
      COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS} ${DEVIBE_PACKAGE_FILES_DIR}/redist
      VERBATIM)
  else()
    message(WARNING "Devibe packaging: the Visual C++ runtime DLLs were not found; exported games will need the runtime installed")
  endif()

  # Setup.exe's program (tools/setup_stub): the export sticks a game's zip to its end.
  if(EXISTS ${PROJECT_SOURCE_DIR}/tools/setup_stub/CMakeLists.txt)
    add_subdirectory(${PROJECT_SOURCE_DIR}/tools/setup_stub ${CMAKE_BINARY_DIR}/setup_stub)
    add_dependencies(DevibeSandbox DevibeSetupStub)
  endif()
endif()

# Packaging (docs/packaging.md).

# The parts, without a window: settings, checks, zip, icon, version information, Steam scripts.
add_executable(test_packaging test_packaging.cpp)
target_link_libraries(test_packaging PRIVATE devibe_packaging)
target_include_directories(test_packaging PRIVATE ${PROJECT_SOURCE_DIR}/tests)
devibe_set_warnings(test_packaging)
devibe_setup_executable(test_packaging)
set_target_properties(test_packaging PROPERTIES FOLDER "Tests")
target_compile_definitions(test_packaging PRIVATE DEVIBE_BINARY_DIR="${CMAKE_CURRENT_BINARY_DIR}")
add_test(NAME packaging COMMAND test_packaging)
set_tests_properties(packaging PROPERTIES LABELS "unit" TIMEOUT 60)

# The whole export with the real engine program: a fresh project in the build folder becomes a
# game folder, a zip, Setup.exe and a Steam folder; the icon and version are read back from the
# exe, the zip is unpacked somewhere else and the game is started from there without a window;
# Setup.exe installs into the build folder and uninstalls again.
add_executable(test_package_export test_package_export.cpp)
target_link_libraries(test_package_export PRIVATE devibe_packaging)
target_include_directories(test_package_export PRIVATE ${PROJECT_SOURCE_DIR}/tests)
devibe_set_warnings(test_package_export)
devibe_setup_executable(test_package_export)
set_target_properties(test_package_export PROPERTIES FOLDER "Tests")
add_dependencies(test_package_export DevibeSandbox)
add_test(NAME package_export
         COMMAND test_package_export $<TARGET_FILE:DevibeSandbox> ${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/export_test)
set_tests_properties(package_export PROPERTIES LABELS "gpu" TIMEOUT 300)

# The same through the console, as the AI does it in the background (no window).
add_test(NAME sandbox_package_console
         COMMAND DevibeSandbox --project ${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/export_test/MyGame --run
                 "package set version 2.0.0; package set zip false; package set installer false; package set steam false; package check; package export; package")
set_tests_properties(sandbox_package_console PROPERTIES LABELS "gpu" TIMEOUT 300 DEPENDS package_export)

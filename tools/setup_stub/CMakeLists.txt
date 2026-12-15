# DevibeSetupStub.exe: the program inside every Setup.exe the export makes (docs/packaging.md).
# It stands alone: only Windows itself is needed to run it (static C runtime, no engine code),
# because it is the first thing started on a player's PC, before any runtime DLL is there.
add_executable(DevibeSetupStub WIN32 setup_stub.cpp setup_stub.rc)
target_include_directories(DevibeSetupStub SYSTEM PRIVATE ${stb_SOURCE_DIR})
target_compile_definitions(DevibeSetupStub PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(DevibeSetupStub PRIVATE comctl32 shlwapi ole32 uuid shell32 advapi32)
set_target_properties(DevibeSetupStub PROPERTIES MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
# The memory checker (asan preset) would make it need a DLL again: this one program is built without it.
get_target_property(stub_options DevibeSetupStub COMPILE_OPTIONS)
if(stub_options)
  list(REMOVE_ITEM stub_options /fsanitize=address -fsanitize=address,undefined)
  set_target_properties(DevibeSetupStub PROPERTIES COMPILE_OPTIONS "${stub_options}")
endif()
if(MSVC)
  target_compile_options(DevibeSetupStub PRIVATE /W4 /utf-8)
  target_link_options(DevibeSetupStub PRIVATE /MANIFEST:NO)  # the manifest is in setup_stub.rc
endif()
set_target_properties(DevibeSetupStub PROPERTIES
  FOLDER "Tools"
  RUNTIME_OUTPUT_DIRECTORY ${CMAKE_RUNTIME_OUTPUT_DIRECTORY})

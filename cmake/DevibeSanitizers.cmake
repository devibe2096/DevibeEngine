# AddressSanitizer (ASan): finds buffer overruns, use-after-free and similar memory bugs at run time.
# Turned on with -DDEVIBE_ENABLE_ASAN=ON (the "asan" preset does this).

if(DEVIBE_ENABLE_ASAN)
  if(MSVC)
    add_compile_options(/fsanitize=address /Zi)
    add_link_options(/INCREMENTAL:NO /DEBUG)
    # Run-time checks (/RTC1) cannot be combined with ASan.
    foreach(flag_var CMAKE_C_FLAGS_DEBUG CMAKE_CXX_FLAGS_DEBUG)
      string(REGEX REPLACE "/RTC[1csu]+" "" ${flag_var} "${${flag_var}}")
    endforeach()
    get_filename_component(DEVIBE_ASAN_RUNTIME_DIR "${CMAKE_CXX_COMPILER}" DIRECTORY)
  else()
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
  endif()
  message(STATUS "Devibe: AddressSanitizer ON")
endif()

# Copies the ASan runtime DLL next to an executable so it can be started directly (Windows only).
function(devibe_setup_executable target)
  if(DEVIBE_ENABLE_ASAN AND MSVC)
    foreach(dll clang_rt.asan_dynamic-x86_64.dll clang_rt.asan_dbg_dynamic-x86_64.dll)
      if(EXISTS "${DEVIBE_ASAN_RUNTIME_DIR}/${dll}")
        add_custom_command(TARGET ${target} POST_BUILD
          COMMAND ${CMAKE_COMMAND} -E copy_if_different
                  "${DEVIBE_ASAN_RUNTIME_DIR}/${dll}" "$<TARGET_FILE_DIR:${target}>")
      endif()
    endforeach()
  endif()
endfunction()

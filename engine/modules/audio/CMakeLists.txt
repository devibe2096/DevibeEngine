option(DEVIBE_MODULE_AUDIO "Module audio: AudioStreamPlayer / AudioStreamPlayer3D (miniaudio)" ON)
if(DEVIBE_MODULE_AUDIO)
  # miniaudio: one-file audio library (playback, wav/mp3/flac decoding, 3D sound). Pinned version.
  # Only its sources are used (SOURCE_SUBDIR points nowhere so its own CMake project is not added).
  FetchContent_Declare(miniaudio
    URL https://github.com/mackron/miniaudio/archive/refs/tags/0.11.26.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SOURCE_SUBDIR no-cmake)
  FetchContent_MakeAvailable(miniaudio)
endif()

devibe_module(NAME audio
  DESCRIPTION "AudioStreamPlayer / AudioStreamPlayer3D nodes (miniaudio)"
  SOURCES src/audio.cpp src/miniaudio_impl.c)

if(TARGET devibe_mod_audio)
  target_include_directories(devibe_mod_audio SYSTEM PRIVATE ${miniaudio_SOURCE_DIR})
  # the C file is third-party code: no engine warnings for it
  set_source_files_properties(src/miniaudio_impl.c PROPERTIES COMPILE_OPTIONS "$<$<C_COMPILER_ID:MSVC>:/W0>")
endif()

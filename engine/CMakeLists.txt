# devibe_core: engine logic that needs no window or GPU (ECS, scene, math, image files).
#              Tests link only this, so they run anywhere.
add_library(devibe_core STATIC
  src/core/image_io.cpp
  src/core/build_log.cpp
  src/core/diff.cpp
  src/platform/keys.cpp
  src/input/actions.cpp
  src/interchange/gltf.cpp
  src/canvas/font.cpp
  src/canvas/canvas.cpp
  src/canvas/canvas_renderer.cpp
  src/interchange/tables.cpp
  src/scene/camera.cpp
  src/scene/systems.cpp
  src/scene/procedural.cpp
  src/scene/prefabs.cpp
  src/scene/scene_data.cpp
  src/scene/picking.cpp
  src/scene/scene_world.cpp)
target_include_directories(devibe_core PUBLIC include)
target_link_libraries(devibe_core PUBLIC glm::glm PRIVATE stb nlohmann_json::nlohmann_json)
target_compile_definitions(devibe_core PUBLIC GLM_FORCE_SILENT_WARNINGS)
devibe_set_warnings(devibe_core)

# devibe_runtime: window, keyboard, rendering backend, editor UI.
# All graphics-API code is in src/render/<backend>/ (only OpenGL for now).
add_library(devibe_runtime STATIC
  src/platform/window_glfw.cpp
  src/render/gl/gl_functions.cpp
  src/render/gl/renderer_gl.cpp
  src/render/gl/imgui_layer_gl.cpp
  src/input/gamepad_sdl3.cpp)
target_include_directories(devibe_runtime PRIVATE src)
target_link_libraries(devibe_runtime PUBLIC devibe_core imgui PRIVATE glfw)
target_compile_definitions(devibe_runtime PUBLIC GLFW_INCLUDE_NONE)
if(DEVIBE_WITH_SDL3)
  target_link_libraries(devibe_runtime PRIVATE SDL3::SDL3-static)
  target_compile_definitions(devibe_runtime PRIVATE DEVIBE_HAS_SDL3)
endif()
devibe_set_warnings(devibe_runtime)

set_target_properties(devibe_core devibe_runtime PROPERTIES FOLDER "Engine")

devibe_module(NAME collision
  DESCRIPTION "Collision like Unreal's: channels, Ignore / Overlap / Block, presets, traces, sweeps, overlap and hit events (3D and 2D)"
  SOURCES src/shapes.cpp src/settings.cpp src/world.cpp src/nodes.cpp)

if(TARGET devibe_mod_collision)
  target_link_libraries(devibe_mod_collision PRIVATE nlohmann_json::nlohmann_json)  # collision.json
endif()

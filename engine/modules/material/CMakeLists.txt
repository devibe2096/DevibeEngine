devibe_module(NAME material
  DESCRIPTION "Materials made of nodes like Unreal's Material Editor: graph, compiler to the renderer's material steps, *.material.json files (3D lit physically, 2D and UI unlit)"
  SOURCES src/nodes.cpp src/graph.cpp src/library.cpp)

if(TARGET devibe_mod_material)
  target_link_libraries(devibe_mod_material PRIVATE nlohmann_json::nlohmann_json)  # *.material.json
endif()

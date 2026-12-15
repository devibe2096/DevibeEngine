devibe_module(NAME sequencer
  DESCRIPTION "Cutscenes on a timeline like Unreal's Sequencer: tracks with keys, camera cuts, triggers, fades; Camera3D (3D, 2D and UI nodes)"
  SOURCES src/sequencer.cpp)

if(TARGET devibe_mod_sequencer)
  target_link_libraries(devibe_mod_sequencer PRIVATE nlohmann_json::nlohmann_json)  # the sequence is kept as JSON in its node
endif()

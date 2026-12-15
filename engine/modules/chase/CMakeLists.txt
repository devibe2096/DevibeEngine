devibe_module(NAME chase
  DESCRIPTION "Tag game nodes (arena, walls, player, enemy) and a learned chaser run from a policy JSON"
  SOURCES src/chase_sim.cpp src/chase_obs.cpp src/mlp_policy.cpp src/chase_nodes.cpp)

if(TARGET devibe_mod_chase)
  target_link_libraries(devibe_mod_chase PRIVATE nlohmann_json::nlohmann_json)
  # The enemy can follow a state tree when that module is built (it is not needed otherwise).
  if(TARGET devibe_mod_statetree)
    target_link_libraries(devibe_mod_chase PUBLIC devibe_mod_statetree)
  endif()

  # The same simulation as a DLL for training (tools/chase_rl loads it with ctypes). Not with ASan:
  # Python could not load the sanitizer runtime.
  if(NOT DEVIBE_ENABLE_ASAN)
    add_library(devibe_chase_sim SHARED src/chase_sim.cpp src/chase_obs.cpp src/chase_capi.cpp)
    target_include_directories(devibe_chase_sim PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
    target_link_libraries(devibe_chase_sim PRIVATE glm::glm)
    set_target_properties(devibe_chase_sim PROPERTIES FOLDER "Engine/Modules")
    devibe_set_warnings(devibe_chase_sim)
  endif()
endif()

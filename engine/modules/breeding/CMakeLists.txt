devibe_module(NAME breeding
  DESCRIPTION "Breeding lab: genes, pairing (crossover + mutation), trials, selection and the family tree"
  SOURCES src/genetics.cpp src/creature_art.cpp src/breeding_lab.cpp src/lab_views_main.cpp src/lab_views_tabs.cpp)

if(TARGET devibe_mod_breeding)
  target_link_libraries(devibe_mod_breeding PRIVATE nlohmann_json::nlohmann_json)
endif()

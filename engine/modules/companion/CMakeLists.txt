devibe_module(NAME companion
  DESCRIPTION "A character that talks through a local LLM and grows by reinforcement learning (a part for raising sims)"
  SOURCES src/defs.cpp src/text.cpp src/brain.cpp src/persona.cpp src/memory.cpp src/lines.cpp
          src/http_stream.cpp src/llm_client.cpp src/companion.cpp src/stage_view.cpp src/companion_nodes.cpp)

if(TARGET devibe_mod_companion)
  find_package(Threads REQUIRED)
  target_link_libraries(devibe_mod_companion PRIVATE nlohmann_json::nlohmann_json Threads::Threads)
  if(WIN32)
    target_link_libraries(devibe_mod_companion PRIVATE ws2_32)  # sockets: the LLM runs on this computer (Ollama)
  endif()
endif()

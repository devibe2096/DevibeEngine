# Logic tests: no window or GPU needed.
foreach(name ecs movement camera scene interchange canvas input project panels nodes node_world)
  add_executable(test_${name} test_${name}.cpp)
  target_link_libraries(test_${name} PRIVATE devibe_core nlohmann_json::nlohmann_json)
  devibe_set_warnings(test_${name})
  devibe_setup_executable(test_${name})
  set_target_properties(test_${name} PROPERTIES FOLDER "Tests")
  add_test(NAME ${name} COMMAND test_${name})
  set_tests_properties(${name} PROPERTIES LABELS "unit" TIMEOUT 60)
  target_compile_definitions(test_${name} PRIVATE DEVIBE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
endforeach()

# Runs the real app hidden for 90 frames with simulated W+D keys and checks the
# character really moved diagonally. Needs a GPU / OpenGL 3.3.
add_test(NAME sandbox_diagonal_walk
         COMMAND DevibeSandbox --hidden --demo --frames 90 --selftest)
set_tests_properties(sandbox_diagonal_walk PROPERTIES LABELS "gpu" TIMEOUT 120)

# Runs the editor hidden with a simulated mouse: place a cube, click it, undo, redo, drag it,
# then save the scene, load it back and check nothing changed.
add_test(NAME sandbox_editor_mouse
         COMMAND DevibeSandbox --hidden --edit-demo --frames 40 --selftest
                 --save "${CMAKE_CURRENT_BINARY_DIR}/editor_test.scene.json")
set_tests_properties(sandbox_editor_mouse PROPERTIES LABELS "gpu" TIMEOUT 120)

# Plays with a simulated mouse on the game UI layer: slider, check box, typing, hide button.
add_test(NAME sandbox_game_ui
         COMMAND DevibeSandbox --hidden --new --ui-demo --frames 20 --selftest)
set_tests_properties(sandbox_game_ui PROPERTIES LABELS "gpu" TIMEOUT 120)

# A pretend Switch Pro controller: the stick walks, B (South) jumps, A (East) confirms.
add_test(NAME sandbox_controller
         COMMAND DevibeSandbox --hidden --new --pad-demo --frames 60 --selftest)
set_tests_properties(sandbox_controller PROPERTIES LABELS "gpu" TIMEOUT 120)

# Exports the starter scene for other engines (glTF / CSV / parameters) and reads it back.
add_test(NAME sandbox_export
         COMMAND DevibeSandbox --hidden --new --frames 5 --selftest
                 --export "${CMAKE_CURRENT_BINARY_DIR}/export_test")
set_tests_properties(sandbox_export PROPERTIES LABELS "gpu" TIMEOUT 120)

# Proves AddressSanitizer is really active: this program has a memory bug on purpose,
# and the test passes only if ASan stops it.
if(DEVIBE_ENABLE_ASAN)
  add_executable(asan_canary asan_canary.cpp)
  devibe_setup_executable(asan_canary)
  set_target_properties(asan_canary PROPERTIES FOLDER "Tests")
  add_test(NAME asan_catches_memory_bug COMMAND asan_canary)
  set_tests_properties(asan_catches_memory_bug PROPERTIES WILL_FAIL TRUE LABELS "asan" TIMEOUT 60)
endif()

# The splash screen draws (picture, progress bar, text, version) without errors.
add_test(NAME sandbox_splash
         COMMAND DevibeSandbox --splash-shot ${CMAKE_BINARY_DIR}/splash_test.png)
set_tests_properties(sandbox_splash PROPERTIES LABELS "gpu" TIMEOUT 60)

# Play mode: lift the block in front (F), walk, put it down on a whole-meter grid cell.
add_test(NAME sandbox_carry
         COMMAND DevibeSandbox --hidden --new --carry-demo --frames 50 --selftest)
set_tests_properties(sandbox_carry PROPERTIES LABELS "gpu" TIMEOUT 120)

# Corner axes: after clicking an axis, a middle click goes back to the earlier view and projection.
add_test(NAME sandbox_axes_back
         COMMAND DevibeSandbox --hidden --new --frames 3 --axes-back-test --selftest)
set_tests_properties(sandbox_axes_back PROPERTIES LABELS "gpu" TIMEOUT 120)

# HD-2D post process volume: the bloom, blur and color passes run and the frame is drawn.
add_test(NAME sandbox_hd2d
         COMMAND DevibeSandbox --hidden --new --hd2d --play --frames 10 --selftest)
set_tests_properties(sandbox_hd2d PROPERTIES LABELS "gpu" TIMEOUT 120)

# Placed lights (sun, sky, lamp, spot) together with an HD-2D volume: draws in play mode.
add_test(NAME sandbox_lights
         COMMAND DevibeSandbox --hidden --new --lights-demo --hd2d --play --frames 10 --selftest)
set_tests_properties(sandbox_lights PROPERTIES LABELS "gpu" TIMEOUT 120)

# Godot-style view controls: right-drag look, right + W/E fly, middle-drag orbit, Shift+middle pan, W/E/R handle keys.
add_test(NAME sandbox_camera
         COMMAND DevibeSandbox --hidden --new --camera-demo --frames 66 --selftest)
set_tests_properties(sandbox_camera PROPERTIES LABELS "gpu" TIMEOUT 120)

# Fast Scene and FileSystem panels, hidden, in a fresh project in the temp folder: add scenes
# (with pictures of the 3D view), duplicate, groups, reorder, check marks, Edit / Run Scene,
# back / forward, filter, folder colors.
add_test(NAME sandbox_panels
         COMMAND DevibeSandbox --hidden --panels-demo --frames 12 --selftest)
set_tests_properties(sandbox_panels PROPERTIES LABELS "gpu" TIMEOUT 120)

# The console without a window (what the AI uses in the background): place, undo / redo, play,
# save and open again, a picture. Any failed command makes the exit code 1.
add_test(NAME sandbox_console
         COMMAND DevibeSandbox --new --run
                 "status; kinds; place cube 3 0 3; expect count 45; undo; expect count 44; redo; list; select 0; play; frames 10; edit; save ${CMAKE_CURRENT_BINARY_DIR}/console_test.scene.json; new; open ${CMAKE_CURRENT_BINARY_DIR}/console_test.scene.json; expect count 45; screenshot ${CMAKE_CURRENT_BINARY_DIR}/console_shot.png")
set_tests_properties(sandbox_console PROPERTIES LABELS "gpu" TIMEOUT 120)

# A command it does not know must make the exit code 1 (so a script notices).
add_test(NAME sandbox_console_fails
         COMMAND DevibeSandbox --new --run "status; no-such-command")
set_tests_properties(sandbox_console_fails PROPERTIES LABELS "gpu" TIMEOUT 120 WILL_FAIL TRUE)

# The node tree from the console (Godot-like scenes): add a group and a box, move the group (the box
# follows), change the box's shape, hide / show, reparent keeping the place, undo, save and open again.
add_test(NAME sandbox_nodes
         COMMAND DevibeSandbox --new --run
                 "expect nodes 45; add Node3D Scene Group; add MeshInstance3D Scene/Group Box; expect nodes 47; expect count 45; set Scene/Group position 0 0 5; set Scene/Group/Box position 1 0 0; expect prop Scene/Group/Box position 1 0 0; set Scene/Group/Box mesh 4; expect count 45; set Scene/Group visible false; expect count 44; set Scene/Group visible true; expect count 45; reparent Scene/Group/Box Scene; expect prop Scene/Box position 1 0 5; undo; expect prop Scene/Group/Box position 1 0 0; tree; save ${CMAKE_CURRENT_BINARY_DIR}/nodes_test.scene.json; new; expect nodes 45; open ${CMAKE_CURRENT_BINARY_DIR}/nodes_test.scene.json; expect nodes 47; expect prop Scene/Group position 0 0 5; expect prop Scene/Group/Box mesh 4; remove Scene/Group; expect nodes 45; expect count 44")
set_tests_properties(sandbox_nodes PROPERTIES LABELS "gpu" TIMEOUT 120)

# Optional modules (2d, ui ...): one test that checks whichever modules are ON.
add_executable(test_modules test_modules.cpp)
target_link_libraries(test_modules PRIVATE devibe_core)
devibe_link_modules(test_modules)
devibe_set_warnings(test_modules)
devibe_setup_executable(test_modules)
set_target_properties(test_modules PROPERTIES FOLDER "Tests")
add_test(NAME modules COMMAND test_modules)
set_tests_properties(modules PROPERTIES LABELS "unit" TIMEOUT 60)
target_compile_definitions(test_modules PRIVATE DEVIBE_BINARY_DIR="${CMAKE_CURRENT_BINARY_DIR}")

# Game UI and 2D nodes in the editor (needs the ui and 2d modules): build a centered menu, check the
# layout, the 2D view, save / open, then press the button and the checkbox in play.
if(DEVIBE_MODULE_UI AND DEVIBE_MODULE_2D)
  add_test(NAME sandbox_ui
           COMMAND DevibeSandbox --new --run
                   "modules; add Control Scene HUD; expect prop Scene/HUD anchors_preset 16; add VBoxContainer Scene/HUD Menu; set Scene/HUD/Menu anchors_preset 9; set Scene/HUD/Menu custom_minimum_size 240 0; add Label Scene/HUD/Menu Title; set Scene/HUD/Menu/Title text ゲーム; add Button Scene/HUD/Menu Start; add CheckBox Scene/HUD/Menu Sound; expect rect Scene/HUD 0 0 1280 720; expect rect Scene/HUD/Menu/Start 520 340 240 34; add ProgressBar Scene/HUD HP; set Scene/HUD/HP anchors_preset 2; expect rect Scene/HUD/HP 1120 0 160 48; add Sprite2D Scene Hero; set Scene/Hero position 200 500; view 2d; frames 3; save ${CMAKE_CURRENT_BINARY_DIR}/ui_test.scene.json; new; open ${CMAKE_CURRENT_BINARY_DIR}/ui_test.scene.json; expect prop Scene/HUD/Menu/Title text ゲーム; expect rect Scene/HUD/Menu/Start 520 340 240 34; play; frames 2; uiclick Scene/HUD/Menu/Start; uiclick Scene/HUD/Menu/Sound; expect prop Scene/HUD/Menu/Sound button_pressed true")
  set_tests_properties(sandbox_ui PROPERTIES LABELS "gpu" TIMEOUT 120)
endif()

# Timers and tweens in play (animation module): a box goes up in 1 s, and is back when editing again.
if(DEVIBE_MODULE_ANIMATION)
  add_test(NAME sandbox_anim
           COMMAND DevibeSandbox --new --run
                   "add MeshInstance3D Scene Box; set Scene/Box position 3 0 3; add PropertyTween Scene/Box Up; set Scene/Box/Up to 3 2 3; set Scene/Box/Up ease 0; add Timer Scene Tick; set Scene/Tick wait_time 0.25; play; frames 30; expect prop Scene/Box position 3 1 3; frames 40; expect prop Scene/Box position 3 2 3; edit; expect prop Scene/Box position 3 0 3")
  set_tests_properties(sandbox_anim PROPERTIES LABELS "gpu" TIMEOUT 120)
endif()

# Sound (audio module): a BGM player with autoplay starts in play and stops when editing again.
# Hidden runs use a silent mixer, so nothing reaches the speakers.
if(DEVIBE_MODULE_AUDIO)
  add_test(NAME sandbox_audio
           COMMAND DevibeSandbox --new --run
                   "modules; add AudioStreamPlayer Scene Bgm; set Scene/Bgm stream audio/beep.wav; set Scene/Bgm autoplay true; set Scene/Bgm loop true; add AudioStreamPlayer3D Scene Chime; set Scene/Chime stream audio/beep.wav; play; frames 3; expect playing Scene/Bgm; expect playing Scene/Chime false; sound Scene/Chime; expect playing Scene/Chime; edit; expect playing Scene/Bgm false")
  set_tests_properties(sandbox_audio PROPERTIES LABELS "gpu" TIMEOUT 120)
endif()

# The tag game (chase module): simulation, observation, policy JSON (the trained one is checked
# against Python's answers), the nodes in play; then a round in the real editor, hidden.
if(DEVIBE_MODULE_CHASE)
  add_executable(test_chase test_chase.cpp)
  target_link_libraries(test_chase PRIVATE devibe_core devibe_mod_chase)
  devibe_set_warnings(test_chase)
  devibe_setup_executable(test_chase)
  set_target_properties(test_chase PROPERTIES FOLDER "Tests")
  target_compile_definitions(test_chase PRIVATE DEVIBE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
  add_test(NAME chase COMMAND test_chase)
  set_tests_properties(chase PROPERTIES LABELS "unit" TIMEOUT 60)

  add_test(NAME sandbox_chase
           COMMAND DevibeSandbox --run
                   "modules; open scenes/chase.scene.json; expect prop Scene/Arena/Enemy brain 0; set Scene/Arena/Player position 1040 360; play; frames 25; expect prop Scene/Arena caught_count 1; edit; expect prop Scene/Arena caught_count 0; expect prop Scene/Arena/Player position 1040 360; open scenes/chase_ai.scene.json; expect prop Scene/Arena/Enemy brain 1; play; frames 60; edit; expect prop Scene/Arena/Enemy position 1120 360")
  set_tests_properties(sandbox_chase PROPERTIES LABELS "gpu" TIMEOUT 120)
endif()

# The companion module: learning, personality, memory, lines, save file and the talk flow (no LLM
# needed: built-in lines). The numbers are the same as in the Godot version's tests.
if(DEVIBE_MODULE_COMPANION)
  add_executable(test_companion test_companion.cpp)
  target_link_libraries(test_companion PRIVATE devibe_core devibe_mod_companion)
  devibe_set_warnings(test_companion)
  devibe_setup_executable(test_companion)
  set_target_properties(test_companion PROPERTIES FOLDER "Tests")
  add_test(NAME companion COMMAND test_companion)
  set_tests_properties(companion PROPERTIES LABELS "unit" TIMEOUT 60)

  # The sample scene in the editor (hidden, built-in lines, no save file): one round of
  # "she does something -> praise", then words whose tone becomes the reward, then back to edit.
  add_test(NAME sandbox_companion
           COMMAND DevibeSandbox --project ${PROJECT_SOURCE_DIR}/projects/starter --run
                   "modules; open scenes/companion.scene.json; set Scene/Stage use_llm false; set Scene/Stage autosave false; set Scene/Stage seed 5; expect prop Scene/Stage turn 0; play; frames 3; companion act; companion wait 10; expect prop Scene/Stage turn 1; expect prop Scene/Stage phase 2; companion praise; companion wait 10; expect prop Scene/Stage phase 0; expect prop Scene/Stage feedback_count 1; companion act; companion wait 10; companion say こら！だめでしょ; companion wait 10; expect prop Scene/Stage feedback_count 2; companion say わたしは ミケという猫を飼っている; companion wait 10; expect prop Scene/Stage feedback_count 2; frames 5; edit; expect prop Scene/Stage turn 0")
  set_tests_properties(sandbox_companion PROPERTIES LABELS "gpu" TIMEOUT 120)
endif()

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

# Bigger modules have a test file of their own (tests/test_<module>.cpp), built when the module is ON.
function(devibe_module_test name)
  string(TOUPPER "${name}" upper)
  if(NOT DEVIBE_MODULE_${upper})
    return()
  endif()
  add_executable(test_${name} test_${name}.cpp)
  target_link_libraries(test_${name} PRIVATE devibe_core devibe_mod_${name})
  devibe_set_warnings(test_${name})
  devibe_setup_executable(test_${name})
  set_target_properties(test_${name} PROPERTIES FOLDER "Tests")
  add_test(NAME ${name} COMMAND test_${name})
  set_tests_properties(${name} PROPERTIES LABELS "unit" TIMEOUT 60)
  target_compile_definitions(test_${name} PRIVATE DEVIBE_BINARY_DIR="${CMAKE_CURRENT_BINARY_DIR}")
endfunction()

devibe_module_test(collision)
devibe_module_test(particles)
devibe_module_test(sequencer)
devibe_module_test(material)

# Particle effects (particles module): the GPU's simulation step gives the same particles as the CPU
# reference; ready-made effects come alive in the editor's preview and in play; a one-shot effect ends;
# 2D effects run on the canvas; save and open keeps the emitters.
if(DEVIBE_MODULE_PARTICLES)
  add_test(NAME sandbox_particles
           COMMAND DevibeSandbox --new --run
                   "modules; particles check; effect Fountain; set Scene/Fountain position 2 0 2; frames 60; expect particles Scene/Fountain/Emitter 200; particles Scene/Fountain/Emitter; effect Fire; frames 30; expect particles Scene/Fire/Flames 50; expect particles Scene/Fire/Smoke 3; add ParticleSystem3D Scene Plain; expect nodes 53; frames 20; expect particles Scene/Plain/Emitter 30; set Scene/Plain/Emitter template 6; frames 20; expect particles Scene/Plain/Emitter 20; set Scene/Plain/Emitter spawn_rate 0; frames 600; expect particles Scene/Plain/Emitter 0 0; save ${CMAKE_CURRENT_BINARY_DIR}/particles_test.scene.json; play; frames 5; expect particles Scene/Fountain/Emitter 1 60; frames 60; expect particles Scene/Fountain/Emitter 200; effect Explosion; frames 3; expect particles Scene/Explosion/Flash 400; frames 240; expect particles Scene/Explosion/Flash 0 0; particles restart Scene/Explosion; frames 3; expect particles Scene/Explosion/Flash 400; edit; expect nodes 53; new 2d; effect Snow Scene 2d; frames 30; expect particles Scene/Snow/Flakes 100; play; frames 20; expect particles Scene/Snow/Flakes 100; edit; new; open ${CMAKE_CURRENT_BINARY_DIR}/particles_test.scene.json; expect prop Scene/Fire/Smoke sprite 3; frames 30; expect particles Scene/Fire/Flames 50")
  set_tests_properties(sandbox_particles PROPERTIES LABELS "gpu" TIMEOUT 120)
endif()

# Materials made of nodes (material module), in a project made new in the temp folder: the graphics
# card computes every node and every ready-made material like the CPU does; a material file is
# made, put on a shape, changed from the console (a node added and wired), broken (two numbers into
# a color: an error, the last good look stays) and mended; see-through, glowing and cut-out
# materials draw; the material editor window draws; save / open keeps the material; a sprite in a
# 2D scene is drawn by a material too.
if(DEVIBE_MODULE_MATERIAL AND DEVIBE_MODULE_2D)
  add_test(NAME sandbox_material
           COMMAND DevibeSandbox --fresh-project MaterialTest --new --run
                   "modules; material check; material new Metal Gold; expect material materials/Gold.material.json ok; expect material materials/Gold.material.json params 1; expect material materials/Gold.material.json nodes 4; add MeshInstance3D Scene Ball; set Scene/Ball mesh 4; set Scene/Ball position 2 0 2; set Scene/Ball material materials/Gold.material.json; frames 3; material add materials/Gold.material.json Multiply; material connect materials/Gold.material.json 2 out 5 a; material value materials/Gold.material.json 5 b 0.5; material connect materials/Gold.material.json 5 out out baseColor; expect material materials/Gold.material.json ok; expect material materials/Gold.material.json nodes 5; frames 3; material add materials/Gold.material.json TexCoord; material connect materials/Gold.material.json 6 out out baseColor; expect material materials/Gold.material.json error; frames 3; material connect materials/Gold.material.json 5 out out baseColor; expect material materials/Gold.material.json ok; material new Water Pond; material new Hologram Holo; material new Dissolve Melt; add MeshInstance3D Scene Pool; set Scene/Pool material materials/Pond.material.json; add MeshInstance3D Scene Ghost; set Scene/Ghost material materials/Holo.material.json; add MeshInstance3D Scene Wall; set Scene/Wall material materials/Melt.material.json; frames 5; material open materials/Pond.material.json; frames 4; material info materials/Pond.material.json; material; play; frames 5; edit; save scenes/materials.scene.json; new; open scenes/materials.scene.json; expect prop Scene/Ball material materials/Gold.material.json; frames 3; new 2d; add Sprite2D Scene Hero; material new SpriteFlash Flash; set Scene/Hero material materials/Flash.material.json; frames 3; play; frames 3; edit; expect prop Scene/Hero material materials/Flash.material.json")
  set_tests_properties(sandbox_material PROPERTIES LABELS "gpu" TIMEOUT 120)
endif()

# Shadows of the sun and the lens / film / ambient occlusion settings of a post process volume
# (docs/rendering.md), measured in the picture of the game: the ground behind a box is as bright as
# open ground until the sun casts shadows, then darker (less so with a faint shadow); the corner by
# the box gets darker with ambient occlusion while open ground does not; a picture that is too
# bright is cut off at white without a tonemapper and rolls off below white with ACES; chromatic
# aberration and film grain draw; save / open keeps the sun's and the volume's settings.
add_test(NAME sandbox_rendering
         COMMAND DevibeSandbox --fresh-project RenderTest --new --run
"add MeshInstance3D Scene Box; set Scene/Box position 0 0 2; add DirectionalLight3D Scene Sun; set Scene/Sun rotation_degrees -50 0 0; play; frames 3; expect brighter 0.3 0 0.75 2.3 0 0.75 -0.03; edit; set Scene/Sun shadow_enabled true; play; frames 3; expect brighter 2.3 0 0.75 0.3 0 0.75 0.12; edit; set Scene/Sun shadow_strength 0.2; play; frames 3; expect brighter 2.3 0 0.75 0.3 0 0.75 0.02; expect brighter 0.3 0 0.75 2.3 0 0.75 -0.09; edit; set Scene/Sun shadow_strength 0.85; add PostProcessVolume3D Scene Look; post Scene/Look unbound true; play; frames 3; expect brighter 0 0 2.62 -2 0 2.62 -0.04; edit; post Scene/Look ambientOcclusion.intensity 1; play; frames 3; expect brighter -2 0 2.62 0 0 2.62 0.1; expect brighter 2.3 0 0.75 0.3 0 0.75 0.12; edit; post Scene/Look ambientOcclusion.intensity 0; post Scene/Look color.exposure 1.5; play; frames 3; expect shade 2.3 0 0.75 0.99 1.0; edit; post Scene/Look lens.tonemapper aces; play; frames 3; expect shade 2.3 0 0.75 0.85 0.975; edit; post Scene/Look lens.chromaticAberration 1; post Scene/Look lens.filmGrain 1; play; frames 3; expect shade 2.3 0 0.75 0.8 1.0; edit; save scenes/render.scene.json; new; open scenes/render.scene.json; expect prop Scene/Sun shadow_enabled true; expect prop Scene/Sun shadow_strength 0.85; play; frames 3; expect shade 2.3 0 0.75 0.8 0.98; expect brighter 2.3 0 0.75 0.3 0 0.75 0.05")
set_tests_properties(sandbox_rendering PROPERTIES LABELS "gpu" TIMEOUT 120)

# Cutscenes (sequencer module): a door lifted by keys, a camera cut, a fade, a trigger that starts an
# effect. While editing: a moment is shown in the scene, saving keeps the scene as placed, "auto key"
# turns a change into a key, undo takes it back, a renamed node keeps its track. In play: the
# sequence runs by itself, the camera of the cut shows the picture, the trigger starts the effect,
# walking into a shape starts a second sequence. Then save / open.
if(DEVIBE_MODULE_SEQUENCER AND DEVIBE_MODULE_COLLISION AND DEVIBE_MODULE_PARTICLES)
  add_test(NAME sandbox_sequencer
           COMMAND DevibeSandbox --new --run
                   "modules; add MeshInstance3D Scene Door; set Scene/Door position 3 0 3; add Sequence Scene Intro; set Scene/Intro duration 2; seq key Scene/Intro Scene/Door position 0 3 0 3 linear; seq key Scene/Intro Scene/Door position 1 3 2 3 linear; expect seq Scene/Intro tracks 1; expect seq Scene/Intro keys Scene/Door position 2; add Camera3D Scene Cam; set Scene/Cam position 0 5 10; seq cut Scene/Intro 0 Scene/Cam; seq cut Scene/Intro 1.5 game; seq fade Scene/Intro 0 1; seq fade Scene/Intro 0.5 0; effect Explosion; set Scene/Explosion autoplay false; seq trigger Scene/Intro 0.5 Scene/Explosion; seq info Scene/Intro; panel sequencer; seq show Scene/Intro 0.5; expect prop Scene/Door position 3 1 3; expect fade 0 0.01; seq show Scene/Intro 0.25; expect fade 0.49 0.51; seq look on; frames 2; expect view 0 5 10 0.05; seq look off; frames 2; seq select key 0 1; frames 2; seq select cut 0; frames 2; seq select trigger 0; frames 2; seq select fade 1; frames 2; seq select none; save ${CMAKE_CURRENT_BINARY_DIR}/sequencer_test.scene.json; seq autokey on; seq show Scene/Intro 0.75; set Scene/Door position 3 5 3; expect seq Scene/Intro keys Scene/Door position 3; seq show Scene/Intro 0.75; expect prop Scene/Door position 3 5 3; undo; expect seq Scene/Intro keys Scene/Door position 2; expect prop Scene/Door position 3 1.5 3; seq autokey off; rename Scene/Door Gate; seq show Scene/Intro 1; expect prop Scene/Gate position 3 2 3; seq hide; expect prop Scene/Gate position 3 0 3; set Scene/Intro autoplay true; add BoxCollision3D Scene Zone; set Scene/Zone position 0 1 4; set Scene/Zone box_extent 1 1 1; set Scene/Zone collision_preset Trigger; add Sequence Scene Ending; set Scene/Ending duration 1; set Scene/Ending play_on_overlap Scene/Zone; play; frames 16; expect fade 0.49 0.51; frames 15; expect seq Scene/Intro playing; expect seq Scene/Intro time 0.49 0.51; expect prop Scene/Gate position 3 1 3; expect view 0 5 10 0.05; expect seq Scene/Ending stopped; frames 3; expect particles Scene/Explosion/Flash 400; player 0 0 4; frames 3; expect seq Scene/Ending playing; frames 54; expect prop Scene/Gate position 3 2 3; frames 45; expect seq Scene/Intro stopped; expect seq Scene/Ending stopped; edit; expect prop Scene/Gate position 3 0 3; new; open ${CMAKE_CURRENT_BINARY_DIR}/sequencer_test.scene.json; expect prop Scene/Door position 3 0 3; expect seq Scene/Intro keys Scene/Door position 2; seq show Scene/Intro 1; expect prop Scene/Door position 3 2 3")
  set_tests_properties(sandbox_sequencer PROPERTIES LABELS "gpu" TIMEOUT 120)
endif()

# Collision in the editor and in play (collision module): an invisible wall blocks the Camera channel
# but not Visibility, a trace from above finds the top block, the player is stopped by the wall, and
# walking into a trigger and out again gives BeginOverlap / EndOverlap. Editing again puts all back.
if(DEVIBE_MODULE_COLLISION)
  add_test(NAME sandbox_collision
           COMMAND DevibeSandbox --new --run
                   "modules; add BoxCollision3D Scene Wall; set Scene/Wall position 3 1 0; set Scene/Wall box_extent 0.25 1 3; set Scene/Wall collision_preset InvisibleWall; add BoxCollision3D Scene Zone; set Scene/Zone position 0 1 4; set Scene/Zone box_extent 1 1 1; set Scene/Zone collision_preset Trigger; collision; expect trace 1 1 0 10 1 0 Camera Scene/Wall; expect trace 0 1 0 10 1 0 Camera Scene/Player; expect trace 1 1 0 10 1 0 Visibility none; expect trace -4 5 -3 -4 0 -3 Visibility Scene/Cube2; expect overlap Scene/Zone Scene/Player false; collision show on; frames 2; play; frames 2; player 6 0 0; frames 2; expect near Scene/Player 2.45 0 0 0.06; player 0 0 4; frames 2; expect event BeginOverlap Scene/Zone Scene/Player; expect overlap Scene/Zone Scene/Player; player 0 0 0; frames 2; expect event EndOverlap Scene/Zone; events; edit; expect prop Scene/Player position 0 0 0; save ${CMAKE_CURRENT_BINARY_DIR}/collision_test.scene.json; new; open ${CMAKE_CURRENT_BINARY_DIR}/collision_test.scene.json; expect prop Scene/Wall collision_preset InvisibleWall; expect trace 1 1 0 10 1 0 Camera Scene/Wall")
  set_tests_properties(sandbox_collision PROPERTIES LABELS "gpu" TIMEOUT 120)
endif()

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

# State trees (statetree module): conditions, selection, tasks, transitions, the play runtime; then
# a tree in the real editor, hidden (the chase enemy with the "ステートツリー" brain).
if(DEVIBE_MODULE_STATETREE)
  add_executable(test_statetree test_statetree.cpp)
  target_link_libraries(test_statetree PRIVATE devibe_core devibe_mod_statetree)
  devibe_set_warnings(test_statetree)
  devibe_setup_executable(test_statetree)
  set_target_properties(test_statetree PROPERTIES FOLDER "Tests")
  add_test(NAME statetree COMMAND test_statetree)
  set_tests_properties(statetree PROPERTIES LABELS "unit" TIMEOUT 60)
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

  if(DEVIBE_MODULE_STATETREE)
    # The enemy that follows a state tree (chase_statetree.scene.json): it hunts, catches, rests 1 s
    # (the state written on the tree node), hunts again; leaving play puts the scene back.
    add_test(NAME sandbox_statetree
             COMMAND DevibeSandbox --run
                     "open scenes/chase_statetree.scene.json; expect prop Scene/Arena/Enemy brain 2; st; set Scene/Arena/Player position 1040 360; play; frames 3; expect state Scene/Arena/Enemy/Brain Hunt; frames 30; expect prop Scene/Arena caught_count 1; expect state Scene/Arena/Enemy/Brain Rest; expect prop Scene/Arena/Enemy/Brain active_state Rest; frames 52; expect state Scene/Arena/Enemy/Brain Alive; edit; st; expect prop Scene/Arena caught_count 0")
    set_tests_properties(sandbox_statetree PROPERTIES LABELS "gpu" TIMEOUT 120)
  endif()
endif()

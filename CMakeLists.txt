cmake_minimum_required(VERSION 3.24)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")  # tout est dedans : rien a installer sur le PC du joueur
project(StormworkVR VERSION 1.0.0 LANGUAGES CXX RC)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:/W4;/utf-8;/permissive->")

# Chaque module est une bibliotheque. Il n'expose que src/<module>/include, et n'atteint que les
# modules cites apres USES : une dependance interdite ne compile pas. Voir docs/architecture.md.
function(swvr_module name)
  cmake_parse_arguments(M "" "" "SOURCES;USES;LIBS" ${ARGN})
  list(TRANSFORM M_SOURCES PREPEND src/${name}/)
  add_library(swvr_${name} STATIC ${M_SOURCES})
  target_include_directories(swvr_${name} PUBLIC src/${name}/include PRIVATE src/${name})
  list(TRANSFORM M_USES PREPEND swvr_)
  target_link_libraries(swvr_${name} PUBLIC ${M_USES} PRIVATE ${M_LIBS})
endfunction()

swvr_module(core SOURCES avatar.cpp footwork.cpp figure.cpp hand_rig.cpp gestures.cpp aiming.cpp grasp.cpp moving_parts.cpp item_hands.cpp pack.cpp harness.cpp object_carrier.cpp settings.cpp vr_menu.cpp words.cpp solid.cpp climb.cpp wrap.cpp fit_hand.cpp helm.cpp embedded.cpp places.cpp)
swvr_module(hooks SOURCES gl_table.cpp USES core LIBS opengl32)
swvr_module(game SOURCES camera.cpp input.cpp game_keys.cpp body.cpp carrier.cpp scene.cpp held_objects.cpp USES core hooks LIBS user32)
swvr_module(render SOURCES replay.cpp scene_camera.cpp depth_probe.cpp frame_timer.cpp part_tracker.cpp surroundings.cpp USES core hooks LIBS opengl32)
swvr_module(headset SOURCES openxr_headset.cpp openxr_hands.cpp simulated_headset.cpp own_context.cpp hand_model.cpp panel.cpp USES core LIBS opengl32 gdi32 user32 advapi32)
target_include_directories(swvr_headset PRIVATE third_party/openxr)

# Module charge dans le jeu. hands.rc y est lie directement : une bibliotheque statique perdrait la ressource.
configure_file(src/app/version.rc.in ${CMAKE_BINARY_DIR}/version.rc @ONLY)  # nom de l'auteur et version, dans les proprietes des fichiers
add_library(swvr_hook SHARED src/app/module.cpp src/app/vr_mode.cpp src/app/body_moves.cpp src/app/recorder.cpp src/app/pilot.cpp src/app/player_panel.cpp src/app/map_view.cpp src/app/number_entry.cpp src/app/quiet.cpp src/headset/hands.rc ${CMAKE_BINARY_DIR}/version.rc)
target_include_directories(swvr_hook PRIVATE src/app)
target_compile_definitions(swvr_hook PRIVATE SWVR_VERSION="${PROJECT_VERSION}")
target_link_libraries(swvr_hook PRIVATE swvr_game swvr_render swvr_headset opengl32 gdi32 user32 ole32)

# Le lanceur du joueur (fenetre et logo), et sa version en ligne de commande pour les tests.
add_executable(StormworkVR WIN32 src/launcher/window.cpp src/launcher/loader.cpp src/launcher/window.rc ${CMAKE_BINARY_DIR}/version.rc)
target_link_libraries(StormworkVR PRIVATE shell32 user32 gdi32 msimg32 ole32)
add_executable(swvr_load src/launcher/main.cpp src/launcher/loader.cpp)
target_link_libraries(swvr_load PRIVATE shell32 user32)

# Essais : ctest --test-dir build -C Release --output-on-failure. Absents de la copie publique du code.
if(NOT EXISTS ${CMAKE_SOURCE_DIR}/tests)
  return()
endif()
enable_testing()
# body_tests : a part. Kaspersky l'a pris pour un virus le 28/12 (fausse alerte probable, il ne fait que des calculs) ; ne le compiler que si le
# proprietaire du PC l'a autorise : cmake -DSWVR_BODY_TESTS=ON.
option(SWVR_BODY_TESTS "Compiler body_tests" OFF)
set(tests avatar_tests camera_tests gesture_tests aiming_tests touch_tests menu_tests solid_tests climb_tests helm_tests seat_tests fit_tests swim_tests workshop_tests)
if(SWVR_BODY_TESTS)
  list(APPEND tests body_tests)
endif()
foreach(test ${tests})
  add_executable(${test} tests/${test}.cpp)
  target_link_libraries(${test} PRIVATE swvr_core)
  add_test(NAME ${test} COMMAND ${test})
endforeach()
target_compile_definitions(solid_tests PRIVATE DATA="${CMAKE_SOURCE_DIR}/tests/donnees")
target_compile_definitions(avatar_tests PRIVATE DATA="${CMAKE_SOURCE_DIR}/tests/donnees")
if(SWVR_BODY_TESTS)
  target_compile_definitions(body_tests PRIVATE DATA="${CMAKE_SOURCE_DIR}/tests/donnees")
endif()
add_executable(faux_jeu tests/faux_jeu.cpp)
target_link_libraries(faux_jeu PRIVATE swvr_core opengl32 gdi32 user32)
add_test(NAME images_de_reference COMMAND powershell -NoProfile -ExecutionPolicy Bypass -File ${CMAKE_SOURCE_DIR}/tests/images.ps1 -Release $<TARGET_FILE_DIR:swvr_hook>)
set_tests_properties(images_de_reference PROPERTIES SKIP_RETURN_CODE 77)  # anti-triche ouvert : rien ne se charge dans un autre programme

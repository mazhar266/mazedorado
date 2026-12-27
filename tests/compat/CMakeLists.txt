# Projects of version 2 have to work without changes in every later version. The data and the expected results in
# this folder were made with version 2.0 and are not changed any more: a failing test here is a mistake in the engine.
#
#   project/            a small project with every file format, component and prefab feature
#   project-minimal/    only the keys that are required, to see the defaults
#   expected/           what version 2.0 makes of these files, and all components with their defaults
#   pictures/           pictures of version 2.0, drawn by SDL's software renderer
#   saves/, input.json  a saved game of version 2.0 and recorded input for scenes/api
#
# The replays of the samples in tests/smoke belong to the same promise.

# --- Reading and writing files, components and their defaults ------------------

add_executable(maze_test_compat components_test.cpp formats_test.cpp support.cpp support.hpp ../doctest_main.cpp)
target_link_libraries(maze_test_compat PRIVATE maze::runtime SDL3::SDL3 maze::doctest maze_compile_options)
target_compile_definitions(maze_test_compat PRIVATE
    MAZE_COMPAT_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
    MAZE_SAMPLES_DIR="${PROJECT_SOURCE_DIR}/samples")
if(TARGET maze_editor_lib)
    target_sources(maze_test_compat PRIVATE editor_test.cpp)
    target_link_libraries(maze_test_compat PRIVATE maze_editor_lib)
endif()
set(work "${CMAKE_CURRENT_BINARY_DIR}/work")
file(MAKE_DIRECTORY "${work}")
add_test(NAME compat_files COMMAND maze_test_compat WORKING_DIRECTORY "${work}")
set_tests_properties(compat_files PROPERTIES
    LABELS compat TIMEOUT 300 ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy")

# --- The programs --------------------------------------------------------------

set(project "${CMAKE_CURRENT_SOURCE_DIR}/project")
set(player_options --fixed --hidden --strict --no-hot-reload)

if(TARGET maze_player)
    # scripts/api.lua calls every function of the Lua API and checks the results.
    maze_add_run_test(compat_lua compat "compat: 96 functions passed;compat: scene change passed"
        maze_player "${project}" --scene scenes/api --frames 900 ${player_options}
        --input "${CMAKE_CURRENT_SOURCE_DIR}/input.json"
        SAVES "${CMAKE_CURRENT_SOURCE_DIR}/saves")
    maze_add_run_test(compat_minimal compat "" maze_player "${CMAKE_CURRENT_SOURCE_DIR}/project-minimal"
        --frames 10 ${player_options})
endif()
if(TARGET maze_editor)
    maze_add_run_test(compat_editor compat "" maze_editor "${project}" --hidden
        --script "${CMAKE_CURRENT_SOURCE_DIR}/editor.json")
    maze_add_run_test(compat_editor_minimal compat "" maze_editor "${CMAKE_CURRENT_SOURCE_DIR}/project-minimal"
        --hidden --frames 30)
endif()

# --- Pictures ------------------------------------------------------------------

if(TARGET maze_player)
    add_executable(maze_compare_pictures compare_pictures.cpp)
    target_link_libraries(maze_compare_pictures PRIVATE maze::render2d maze::platform maze_compile_options)

    # Fixed steps and recorded input give the same picture in every run. The first level of the tank game is not
    # here because its ships shoot at random.
    function(maze_add_picture_test name directory frames)
        maze_add_run_test(compat_picture_${name} compat "" maze_player "${directory}"
            --frames ${frames} ${player_options} --screenshot picture.png ${ARGN}
            PICTURE "${CMAKE_CURRENT_SOURCE_DIR}/pictures/${name}.png")
    endfunction()
    set(samples "${PROJECT_SOURCE_DIR}/samples")
    maze_add_picture_test(gallery "${project}" 20)
    maze_add_picture_test(tank_title "${samples}/tank" 30)
    maze_add_picture_test(tank_level2 "${samples}/tank" 700
        --scene scenes/level2 --input "${samples}/tank/tests/level2.json")
    maze_add_picture_test(shooter "${samples}/shooter" 700 --input "${samples}/shooter/smoke.json")
    maze_add_picture_test(platformer "${samples}/platformer" 500 --input "${samples}/platformer/smoke.json")
    maze_add_picture_test(rpg "${samples}/rpg" 700 --input "${samples}/rpg/smoke.json")
    maze_add_picture_test(beat_them_up "${samples}/beat-them-up" 800 --input "${samples}/beat-them-up/smoke.json")

    # The comparison must notice when a drawing moves by one unit of the smallest screen scale.
    foreach(name IN ITEMS gallery tank_title tank_level2 shooter platformer rpg beat_them_up)
        set(picture "${CMAKE_CURRENT_SOURCE_DIR}/pictures/${name}.png")
        add_test(NAME compat_picture_moved_${name}
            COMMAND maze_compare_pictures "${picture}" "${picture}" unused.png --must-differ 2 0)
        set_tests_properties(compat_picture_moved_${name} PROPERTIES LABELS compat)
    endforeach()
endif()

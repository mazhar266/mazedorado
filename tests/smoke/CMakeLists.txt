# Runs the real programs without a display; run.cmake decides whether a run is good.
#   maze_add_run_test(<name> <label> <expected text;...> <program> <arguments...>
#                     [SAVES <folder>] [PICTURE <file>])
# SAVES is copied into the empty folder for saved games. PICTURE is compared with the picture that the
# arguments --screenshot picture.png make.
set(maze_run_script "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake")
function(maze_add_run_test name label expect program)
    cmake_parse_arguments(PARSE_ARGV 4 arg "" "SAVES;PICTURE" "")
    set(options "")
    if(arg_SAVES)
        list(APPEND options "-DSAVES=${arg_SAVES}")
    endif()
    if(arg_PICTURE)
        list(APPEND options "-DPICTURE=${arg_PICTURE}" "-DCOMPARE=$<TARGET_FILE:maze_compare_pictures>")
    endif()
    add_test(NAME ${name} COMMAND "${CMAKE_COMMAND}"
        "-DDATA_DIR=${CMAKE_CURRENT_BINARY_DIR}/data/${name}" "-DEXPECT=${expect}" ${options}
        -P "${maze_run_script}" -- "$<TARGET_FILE:${program}>" ${arg_UNPARSED_ARGUMENTS})
    set_tests_properties(${name} PROPERTIES LABELS ${label} TIMEOUT 600)
endfunction()

set(player_options --fixed --hidden --strict --no-hot-reload)

# --- Every sample starts, and its smoke.json plays it past the title screen ----

file(GLOB projects CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/samples/*/project.json")
file(GLOB inputs CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/samples/*/smoke.json")
foreach(project IN LISTS projects)
    get_filename_component(directory "${project}" DIRECTORY)
    get_filename_component(name "${directory}" NAME)
    # Test machines draw 3D games with the processor: a small picture, and not every frame.
    set(drawing "")
    file(READ "${project}" text)
    string(JSON dimension ERROR_VARIABLE no_dimension GET "${text}" dimension)
    if(dimension STREQUAL "3d")
        set(drawing --window 320x180 --draw-every 20)
    endif()
    if(dimension STREQUAL "3d" AND NOT MAZE_ENABLE_3D)
        # This program cannot play it, and must say so instead of crashing.
        if(TARGET maze_player)
            add_test(NAME smoke_refused_${name}
                COMMAND maze_player "${directory}" --frames 30 ${player_options})
            set_tests_properties(smoke_refused_${name} PROPERTIES LABELS smoke TIMEOUT 60
                ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy"
                PASS_REGULAR_EXPRESSION "this program was built without 3D")
        endif()
        continue()
    endif()
    if(TARGET maze_player)
        maze_add_run_test(smoke_${name} smoke "" maze_player "${directory}" --frames 300 ${player_options} ${drawing})
        if("${directory}/smoke.json" IN_LIST inputs)
            maze_add_run_test(smoke_play_${name} smoke "" maze_player "${directory}"
                --frames 900 ${player_options} ${drawing} --input "${directory}/smoke.json")
        endif()
    endif()
    if(TARGET maze_editor)
        maze_add_run_test(smoke_editor_${name} smoke "" maze_editor "${directory}" --frames 30)
    endif()
endforeach()

# --- Long replays from samples/<game>/tests, listed in replays.json ------------

set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/replays.json")
file(READ replays.json replays)
string(JSON count LENGTH "${replays}")
math(EXPR last "${count} - 1")
set(listed "")
foreach(i RANGE ${last})
    foreach(key IN ITEMS game name frames)
        string(JSON ${key} GET "${replays}" ${i} ${key})
    endforeach()
    set(scene "")
    string(JSON scene_id ERROR_VARIABLE no_scene GET "${replays}" ${i} scene)
    if(NOT no_scene)
        set(scene --scene ${scene_id})
    endif()
    set(expect "")
    string(JSON expect_count LENGTH "${replays}" ${i} expect)
    math(EXPR expect_last "${expect_count} - 1")
    foreach(j RANGE ${expect_last})
        string(JSON text GET "${replays}" ${i} expect ${j})
        list(APPEND expect "${text}")
    endforeach()

    # 3D games are drawn by the processor on most test machines, which takes too long for whole playthroughs. The smoke
    # tests above draw them.
    set(drawing "")
    file(READ "${PROJECT_SOURCE_DIR}/samples/${game}/project.json" project)
    string(JSON dimension ERROR_VARIABLE no_dimension GET "${project}" dimension)
    if(dimension STREQUAL "3d")
        set(drawing --draw-every 0)
    endif()

    set(file "${PROJECT_SOURCE_DIR}/samples/${game}/tests/${name}.json")
    list(APPEND listed "${file}")
    if(TARGET maze_player AND (MAZE_ENABLE_3D OR NOT dimension STREQUAL "3d"))
        maze_add_run_test(replay_${game}_${name} replay "${expect}"
            maze_player "${PROJECT_SOURCE_DIR}/samples/${game}" ${scene}
            --frames ${frames} ${player_options} ${drawing} --input "${file}")
        if(frames GREATER 4000)
            # The longest ones start first, so that no processor core is idle at the end.
            set_tests_properties(replay_${game}_${name} PROPERTIES COST ${frames})
        endif()
        if(frames GREATER 20000)
            # Minutes of play, in a debug build on a busy machine: 60 ms for each step instead of 10 minutes for all.
            # The slowest run so far needed 28 ms.
            math(EXPR seconds "${frames} * 60 / 1000")
            set_tests_properties(replay_${game}_${name} PROPERTIES TIMEOUT ${seconds})
        endif()
    endif()
endforeach()

file(GLOB replay_files CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/samples/*/tests/*.json")
foreach(file IN LISTS replay_files)
    if(NOT file IN_LIST listed)
        message(WARNING "${file} is not in tests/smoke/replays.json, so no test runs it")
    endif()
endforeach()

# --- Projects of version 2 -----------------------------------------------------

add_subdirectory(../compat compat)

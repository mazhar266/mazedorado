# Runs the real programs without a display; run.cmake decides whether a run is good.
#   maze_add_run_test(<name> <label> <expected text;...> <program> <arguments...>)
function(maze_add_run_test name label expect program)
    add_test(NAME ${name} COMMAND "${CMAKE_COMMAND}"
        "-DDATA_DIR=${CMAKE_CURRENT_BINARY_DIR}/data/${name}" "-DEXPECT=${expect}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/run.cmake" -- "$<TARGET_FILE:${program}>" ${ARGN})
    set_tests_properties(${name} PROPERTIES LABELS ${label} TIMEOUT 300)
endfunction()

set(player_options --fixed --hidden --strict --no-hot-reload)

# --- Every sample starts, and its smoke.json plays it past the title screen ----

file(GLOB projects CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/samples/*/project.json")
file(GLOB inputs CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/samples/*/smoke.json")
foreach(project IN LISTS projects)
    get_filename_component(directory "${project}" DIRECTORY)
    get_filename_component(name "${directory}" NAME)
    if(TARGET maze_player)
        maze_add_run_test(smoke_${name} smoke "" maze_player "${directory}" --frames 300 ${player_options})
        if("${directory}/smoke.json" IN_LIST inputs)
            maze_add_run_test(smoke_play_${name} smoke "" maze_player "${directory}"
                --frames 900 ${player_options} --input "${directory}/smoke.json")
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

    set(file "${PROJECT_SOURCE_DIR}/samples/${game}/tests/${name}.json")
    list(APPEND listed "${file}")
    if(TARGET maze_player)
        maze_add_run_test(replay_${game}_${name} replay "${expect}"
            maze_player "${PROJECT_SOURCE_DIR}/samples/${game}" ${scene}
            --frames ${frames} ${player_options} --input "${file}")
    endif()
endforeach()

file(GLOB replay_files CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/samples/*/tests/*.json")
foreach(file IN LISTS replay_files)
    if(NOT file IN_LIST listed)
        message(WARNING "${file} is not in tests/smoke/replays.json, so no test runs it")
    endif()
endforeach()

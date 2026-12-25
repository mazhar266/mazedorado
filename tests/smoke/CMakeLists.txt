# Runs real programs without a display. A test fails if the program returns an
# error code, logs at level error, or does not stop.
function(maze_add_smoke_test name program)
    add_test(NAME ${name} COMMAND ${program} ${ARGN} WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    set_tests_properties(${name} PROPERTIES
        LABELS smoke
        TIMEOUT 300
        ENVIRONMENT "${maze_headless_environment}"
        FAIL_REGULAR_EXPRESSION "\\[(ERROR|error)\\]")
endfunction()

file(GLOB projects CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/samples/*/project.json")
file(GLOB inputs CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/samples/*/smoke.json")
foreach(project IN LISTS projects)
    get_filename_component(directory "${project}" DIRECTORY)
    get_filename_component(name "${directory}" NAME)
    if(TARGET maze_player)
        maze_add_smoke_test(smoke_${name} maze_player "${directory}"
            --frames 300 --fixed --hidden --strict --no-hot-reload)
        # smoke.json is an input file that plays the game past its title screen.
        if("${directory}/smoke.json" IN_LIST inputs)
            maze_add_smoke_test(smoke_play_${name} maze_player "${directory}"
                --frames 900 --fixed --hidden --strict --no-hot-reload --input "${directory}/smoke.json")
        endif()
    endif()
    if(TARGET maze_editor)
        maze_add_smoke_test(smoke_editor_${name} maze_editor "${directory}" --frames 30)
    endif()
endforeach()

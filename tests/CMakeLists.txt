# No display, no sound card, and saved games and logs stay in the build directory
# (XDG_DATA_HOME only has an effect on Linux).
set(maze_headless_environment
    SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy "XDG_DATA_HOME=${CMAKE_CURRENT_BINARY_DIR}/data")

# One test program per module, from the .cpp files in tests/<module>/.
foreach(module IN ITEMS core platform ecs assets render2d physics2d audio script scene runtime)
    maze_add_tests(${module} maze_${module})
endforeach()
if(MAZE_BUILD_EDITOR)
    maze_add_tests(editor maze_editor_lib)
    if(TARGET maze_test_editor AND TARGET maze_player)
        # A level saved by the editor is run with the real player.
        add_dependencies(maze_test_editor maze_player)
        target_compile_definitions(maze_test_editor PRIVATE
            MAZE_PLAYER_PROGRAM="$<TARGET_FILE:maze_player>")
    endif()
endif()

add_subdirectory(smoke)

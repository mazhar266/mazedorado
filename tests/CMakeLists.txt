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
endif()

add_subdirectory(smoke)

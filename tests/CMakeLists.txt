# No display, no sound card, and saved games and logs stay in the build directory
# (XDG_DATA_HOME only has an effect on Linux).
set(maze_headless_environment
    SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy "XDG_DATA_HOME=${CMAKE_CURRENT_BINARY_DIR}/data")

# One test program per module, from the .cpp files in tests/<module>/.
foreach(module IN ITEMS core platform ecs assets render2d physics2d audio script scene runtime)
    maze_add_tests(${module} maze_${module})
endforeach()
if(MAZE_ENABLE_3D)
    maze_add_tests(gpu maze_gpu)
    # With a software driver these tests take many minutes, so they run in parts, side by side. "render3d" runs every
    # file that no other part names: a new file is never left out.
    set(render3d_many_objects many_objects_test.cpp)
    set(render3d_effects scene_effects_test.cpp effect_pictures_test.cpp)
    set(render3d_scene scene_draw_test.cpp scene_light_test.cpp scene_limits_test.cpp scene_picture_test.cpp
        scene_settings_test.cpp)
    set(render3d_parts render3d_many_objects render3d_effects render3d_scene)
    set(named "")
    foreach(part IN LISTS render3d_parts)
        foreach(file IN LISTS ${part})
            if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/render3d/${file}")
                message(FATAL_ERROR "${part} names tests/render3d/${file}, which does not exist")
            endif()
        endforeach()
        list(TRANSFORM ${part} PREPEND "*")
        list(APPEND named ${${part}})
    endforeach()
    list(JOIN named "," named)
    maze_add_tests(render3d maze_render3d "-sfe=${named}")
    foreach(part IN LISTS render3d_parts)
        list(JOIN ${part} "," files)
        # A folder for each part, because they can write pictures with the same name.
        set(work "${CMAKE_CURRENT_BINARY_DIR}/work/${part}")
        file(MAKE_DIRECTORY "${work}")
        add_test(NAME ${part} COMMAND maze_test_render3d "-sf=${files}" WORKING_DIRECTORY "${work}")
        set_tests_properties(${part} PROPERTIES ENVIRONMENT "${maze_headless_environment}")
    endforeach()
    set_tests_properties(render3d ${render3d_parts} PROPERTIES LABELS gpu TIMEOUT 900)
    maze_add_tests(model maze_model)
    maze_add_tests(animation3d maze_animation3d)
    target_link_libraries(maze_test_animation3d PRIVATE maze::physics3d) # colliders on animated nodes
    maze_add_tests(physics3d maze_physics3d)
    target_link_libraries(maze_test_script PRIVATE maze::physics3d maze::animation3d maze::model)
    target_compile_definitions(maze_test_script PRIVATE MAZE_ENABLE_3D)
    maze_add_shaders(maze_test_gpu gpu/test.slang
        ENTRIES vertexMain:vertex fragmentMain:fragment texturedMain:fragment bindlessMain:fragment
                meshMain:mesh meshFragmentMain:fragment)
    maze_add_shaders(maze_test_gpu gpu/compute.slang
        ENTRIES layoutMain:compute computeMain:compute drawsMain:compute)
    set_tests_properties(gpu PROPERTIES LABELS gpu)
    # The other tests have no real window. Xvfb is a display that only exists in memory.
    find_program(MAZE_XVFB_RUN xvfb-run)
    mark_as_advanced(MAZE_XVFB_RUN)
    # -noreset: otherwise the display starts again whenever its last window is closed, and the next test can come too early.
    set(maze_xvfb "${MAZE_XVFB_RUN}" -a -s "-screen 0 1280x1024x24 -nolisten tcp -noreset")
    if(MAZE_XVFB_RUN AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
        add_test(NAME gpu_window
            COMMAND ${maze_xvfb} "$<TARGET_FILE:maze_test_gpu>" "-tc=window*"
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/work/gpu")
        set_tests_properties(gpu_window PROPERTIES LABELS gpu TIMEOUT 300
            ENVIRONMENT "SDL_VIDEODRIVER=x11;SDL_AUDIODRIVER=dummy")
    endif()
endif()
if(MAZE_BUILD_EDITOR)
    maze_add_tests(editor maze_editor_lib)
    if(TARGET maze_test_editor AND TARGET maze_player)
        # A level saved by the editor is run with the real player.
        add_dependencies(maze_test_editor maze_player)
        target_compile_definitions(maze_test_editor PRIVATE
            MAZE_PLAYER_PROGRAM="$<TARGET_FILE:maze_player>")
    endif()
    if(MAZE_ENABLE_3D AND TARGET maze_player)
        # The same with 3D scenes. It needs a graphics card or a software driver.
        maze_add_tests(editor3d maze_editor_lib)
        target_link_libraries(maze_test_editor3d PRIVATE maze::gpu)
        add_dependencies(maze_test_editor3d maze_player)
        target_compile_definitions(maze_test_editor3d PRIVATE
            MAZE_PLAYER_PROGRAM="$<TARGET_FILE:maze_player>")
        set_tests_properties(editor3d PROPERTIES LABELS gpu TIMEOUT 900
            ENVIRONMENT "${maze_headless_environment};MAZE_GPU_VALIDATION=1")
    endif()
endif()

add_subdirectory(smoke)
add_subdirectory(docs)
if(MAZE_ENABLE_3D)
    add_subdirectory(renderer2d_gpu)
    target_compile_definitions(maze_test_runtime PRIVATE MAZE_ENABLE_3D)
endif()

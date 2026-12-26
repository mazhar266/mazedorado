# The renderer of 3D projects on engine/gpu, and maze_player with it.

# --- The same tests as for SDL_Renderer ----------------------------------------

set(render2d "${CMAKE_CURRENT_SOURCE_DIR}/../render2d")
add_executable(maze_test_renderer2d_gpu main.cpp support.hpp gpu_test.cpp engine_test.cpp
    "${render2d}/fixture.hpp" "${render2d}/renderer_test.cpp" "${render2d}/scene_test.cpp"
    "${render2d}/text_test.cpp" "${render2d}/tilemap_test.cpp" "${render2d}/unicode_test.cpp")
get_target_property(private_libraries maze_render2d MAZE_PRIVATE_LIBRARIES)
target_link_libraries(maze_test_renderer2d_gpu PRIVATE
    maze::render3d maze::runtime ${private_libraries} maze::doctest maze_compile_options)
target_include_directories(maze_test_renderer2d_gpu PRIVATE
    "${render2d}" "${PROJECT_SOURCE_DIR}/engine/render2d/src")
target_compile_definitions(maze_test_renderer2d_gpu PRIVATE
    create_renderer=create_renderer_for_test
    MAZE_CUBE_PROJECT="${CMAKE_CURRENT_SOURCE_DIR}/../render3d/data/cube"
    MAZE_TEST_DATA_DIR="${render2d}/data"
    MAZE_SAMPLES_DIR="${PROJECT_SOURCE_DIR}/samples")
set(work "${CMAKE_CURRENT_BINARY_DIR}/work")
file(MAKE_DIRECTORY "${work}")
add_test(NAME renderer2d_gpu COMMAND maze_test_renderer2d_gpu WORKING_DIRECTORY "${work}")
set_tests_properties(renderer2d_gpu PROPERTIES LABELS gpu TIMEOUT 300
    ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy")

set(has_xvfb FALSE)
if(MAZE_XVFB_RUN AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(has_xvfb TRUE)
    add_test(NAME renderer2d_gpu_window
        COMMAND "${MAZE_XVFB_RUN}" -a "$<TARGET_FILE:maze_test_renderer2d_gpu>" "-tc=window*"
        WORKING_DIRECTORY "${work}")
    set_tests_properties(renderer2d_gpu_window PROPERTIES LABELS gpu TIMEOUT 300
        ENVIRONMENT "SDL_VIDEODRIVER=x11;SDL_AUDIODRIVER=dummy")
endif()

# --- maze_player ----------------------------------------------------------------

if(NOT TARGET maze_player)
    return()
endif()
set(options --fixed --strict --no-hot-reload)
function(maze_add_gpu_player_test name)
    add_test(NAME ${name} COMMAND "${CMAKE_COMMAND}" "-DPLAYER=$<TARGET_FILE:maze_player>"
        "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/${name}" ${ARGN})
    set_tests_properties(${name} PROPERTIES LABELS gpu TIMEOUT 600)
endfunction()

# Without a graphics card a 3D project must end with a message.
add_test(NAME player_without_graphics_card
    COMMAND "${CMAKE_COMMAND}" "-DPLAYER=$<TARGET_FILE:maze_player>"
        "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/no_card" "-DPROJECT=${CMAKE_CURRENT_SOURCE_DIR}/../render3d/data/cube"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/no_card.cmake")

# The samples of version 2 look the same with both renderers.
if(has_xvfb AND TARGET maze_compare_pictures)
    function(maze_add_same_test name directory frames)
        add_test(NAME gpu_same_${name} COMMAND "${MAZE_XVFB_RUN}" -a "${CMAKE_COMMAND}"
            "-DPLAYER=$<TARGET_FILE:maze_player>" "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/same_${name}"
            "-DPROJECT=${directory}" "-DCOMPARE=$<TARGET_FILE:maze_compare_pictures>"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/same_as_sdl.cmake" -- --frames ${frames} ${options} ${ARGN})
        set_tests_properties(gpu_same_${name} PROPERTIES LABELS gpu TIMEOUT 600)
    endfunction()
    set(samples "${PROJECT_SOURCE_DIR}/samples")
    maze_add_same_test(gallery "${CMAKE_CURRENT_SOURCE_DIR}/../compat/project" 20)
    maze_add_same_test(tank_title "${samples}/tank" 30)
    maze_add_same_test(tank_level2 "${samples}/tank" 700
        --scene scenes/level2 --input "${samples}/tank/tests/level2.json")
    maze_add_same_test(shooter "${samples}/shooter" 700 --input "${samples}/shooter/smoke.json")
    maze_add_same_test(platformer "${samples}/platformer" 500 --input "${samples}/platformer/smoke.json")
    maze_add_same_test(rpg "${samples}/rpg" 700 --input "${samples}/rpg/smoke.json")
    maze_add_same_test(beat_them_up "${samples}/beat-them-up" 800 --input "${samples}/beat-them-up/smoke.json")
endif()

# --- A small 3D project ----------------------------------------------------------

set(cube "${CMAKE_CURRENT_SOURCE_DIR}/../render3d/data/cube")
maze_add_gpu_player_test(gpu_player_cube "-DPROJECT=${cube}" -P "${CMAKE_CURRENT_SOURCE_DIR}/run_3d.cmake" --
    --hidden --frames 10 ${options} --screenshot picture.png)
maze_add_gpu_player_test(gpu_player_benchmark "-DPROJECT=${cube}" -P "${CMAKE_CURRENT_SOURCE_DIR}/run_3d.cmake" --
    --hidden --frames 30 --strict --benchmark benchmark.json)

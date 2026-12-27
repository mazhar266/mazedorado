# The games of the tutorials are made from the text and played, step by step.
if(NOT TARGET maze_player)
    return()
endif()
add_executable(maze_test_docs docs_test.cpp tutorial.cpp tutorial.hpp "${CMAKE_CURRENT_SOURCE_DIR}/../doctest_main.cpp")
target_link_libraries(maze_test_docs PRIVATE maze::platform SDL3::SDL3 maze::doctest maze_compile_options)
target_compile_definitions(maze_test_docs PRIVATE
    MAZE_SOURCE_DIR="${PROJECT_SOURCE_DIR}" MAZE_PLAYER_PROGRAM="$<TARGET_FILE:maze_player>")
add_dependencies(maze_test_docs maze_player)

set(environment SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy)
add_test(NAME docs COMMAND maze_test_docs "-tce=3D:*" WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
set_tests_properties(docs PROPERTIES TIMEOUT 300
    ENVIRONMENT "${environment};MAZE_PREF_DIR=${CMAKE_CURRENT_BINARY_DIR}/data")
if(MAZE_ENABLE_3D)
    target_link_libraries(maze_test_docs PRIVATE maze::gpu)
    target_compile_definitions(maze_test_docs PRIVATE MAZE_ENABLE_3D)
    # Another folder, because both can run at the same time.
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/3d")
    add_test(NAME docs_3d COMMAND maze_test_docs "-tc=3D:*" WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/3d")
    set_tests_properties(docs_3d PROPERTIES LABELS gpu TIMEOUT 600
        ENVIRONMENT "${environment};MAZE_GPU_VALIDATION=1;MAZE_PREF_DIR=${CMAKE_CURRENT_BINARY_DIR}/3d/data")
endif()

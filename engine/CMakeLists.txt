# The module table in docs/architecture.md says which module may use which.
maze_add_module(core PUBLIC maze::json)
maze_add_module(platform PUBLIC maze::core PRIVATE SDL3::SDL3)
maze_add_module(ecs PUBLIC maze::core)
maze_add_module(assets PUBLIC maze::core maze::platform)
maze_add_module(scene PUBLIC maze::core maze::ecs maze::assets)
maze_add_module(render2d
    PUBLIC maze::core maze::platform maze::ecs maze::assets
    PRIVATE SDL3::SDL3 SDL3_image::SDL3_image SDL3_ttf::SDL3_ttf
            maze::harfbuzz maze::sheenbidi maze::unibreak)
maze_add_module(physics2d
    PUBLIC maze::core maze::ecs maze::assets maze::render2d
    PRIVATE box2d::box2d)
maze_add_module(audio
    PUBLIC maze::core maze::ecs maze::assets
    PRIVATE SDL3::SDL3 SDL3_mixer::SDL3_mixer)
maze_add_module(script
    PUBLIC maze::core maze::platform maze::ecs maze::assets maze::scene
           maze::render2d maze::physics2d maze::audio
    PRIVATE maze::sol2)

if(MAZE_ENABLE_3D)
    maze_add_module(gpu PUBLIC maze::core maze::platform PRIVATE maze::nri SDL3::SDL3)
    maze_add_module(model PUBLIC maze::core maze::assets PRIVATE maze::cgltf maze::meshopt maze::stb)
    maze_add_module(physics3d PUBLIC maze::core maze::ecs maze::assets PRIVATE maze::model maze::jolt)
    maze_add_module(animation3d PUBLIC maze::core maze::ecs maze::assets maze::model)
    maze_add_module(render3d
        PUBLIC maze::core maze::platform maze::ecs maze::assets maze::model maze::gpu maze::render2d
        PRIVATE maze::bc7enc)
    include(MazeRenderer2D)
    include(MazeSceneRenderer)
    include(MazeScript3D)
endif()

# The runtime owns the game loop and puts all modules together. The player and the
# editor are thin programs on top of it.
maze_add_module(runtime
    PUBLIC maze::core maze::platform maze::ecs maze::assets maze::scene
           maze::render2d maze::physics2d maze::audio maze::script
    PRIVATE SDL3::SDL3)
if(MAZE_ENABLE_3D)
    # Only src/systems3d.cpp uses the 3D modules; the rest works through the interface in systems3d.hpp.
    target_link_libraries(maze_runtime PRIVATE maze::physics3d maze::animation3d maze::render3d)
    target_compile_definitions(maze_runtime PRIVATE MAZE_ENABLE_3D)
endif()

maze_glob(player_sources "${CMAKE_CURRENT_SOURCE_DIR}/runtime/player")
maze_has_sources(has_player ${player_sources})
if(has_player)
    add_executable(maze_player ${player_sources})
    target_link_libraries(maze_player PRIVATE maze::runtime SDL3::SDL3 maze_compile_options)
    set_target_properties(maze_player PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/bin")
endif()

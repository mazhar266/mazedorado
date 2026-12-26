# Shows what engine/gpu can do on this machine: a spinning textured scene with text and Dear ImGui on top.
#   maze_gpu_demo                                          in a window
#   maze_gpu_demo --headless --frames 60 --screenshot a.png
add_executable(maze_gpu_demo main.cpp overlay.cpp overlay.hpp scene.cpp scene.hpp)
target_link_libraries(maze_gpu_demo PRIVATE
    maze::gpu maze::imgui SDL3::SDL3 SDL3_image::SDL3_image maze_compile_options)
set_target_properties(maze_gpu_demo PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/bin")
maze_add_shaders(maze_gpu_demo scene.slang ENTRIES vertexMain:vertex fragmentMain:fragment)
maze_add_shaders(maze_gpu_demo overlay.slang ENTRIES vertexMain:vertex fragmentMain:fragment)

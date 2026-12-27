# The shaders of the 2D renderer on engine/gpu. Included at the end of engine/CMakeLists.txt.
maze_add_shaders(maze_render3d "${PROJECT_SOURCE_DIR}/engine/render3d/shaders/renderer2d.slang"
    ENTRIES vertexMain:vertex fragmentMain:fragment windowVertexMain:vertex windowMain:fragment)

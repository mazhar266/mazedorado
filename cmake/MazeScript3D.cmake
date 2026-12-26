# The optional 3D part of the module script. Only src/api_3d.cpp uses it. Included in engine/CMakeLists.txt when
# MAZE_ENABLE_3D is ON.
target_link_libraries(maze_script PRIVATE maze::physics3d maze::animation3d)
target_compile_definitions(maze_script PRIVATE MAZE_ENABLE_3D)

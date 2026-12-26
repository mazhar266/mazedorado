# Lists what the engine reads from a glTF file: names of nodes and animations, sizes, levels of detail.
#   maze_model_info fox.glb
add_executable(maze_model_info main.cpp)
target_link_libraries(maze_model_info PRIVATE maze::model maze_compile_options)
set_target_properties(maze_model_info PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/bin")

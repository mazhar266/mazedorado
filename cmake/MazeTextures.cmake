# The encoder for block-compressed textures (BC7 and BC5), private to engine/render3d. Included with MAZE_ENABLE_3D.
#   maze::bc7enc    licence: MIT or public domain
maze_fetch(bc7enc # has no releases
    "${maze_github}/richgel999/bc7enc_rdo/archive/b9438627eef73a1157e84201b6fa6eb2ffd6d9f0.tar.gz"
    bbb33d1dbb6178a3a2c044956c3cc0b8ea9fc2f2903824379dd86f87d53b64c6
    LICENSE)
# rgbcx.cpp holds large tables for BC1, which nobody uses here; it is needed for BC5.
add_library(maze_bc7enc STATIC EXCLUDE_FROM_ALL "${bc7enc_SOURCE_DIR}/bc7enc.cpp" "${bc7enc_SOURCE_DIR}/rgbcx.cpp"
    "${bc7enc_SOURCE_DIR}/bc7decomp.cpp") # for tests
add_library(maze::bc7enc ALIAS maze_bc7enc)
target_compile_features(maze_bc7enc PRIVATE cxx_std_17)
target_include_directories(maze_bc7enc SYSTEM PUBLIC "${bc7enc_SOURCE_DIR}")
if(MSVC)
    target_compile_options(maze_bc7enc PRIVATE /w)
    target_compile_definitions(maze_bc7enc PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(maze_bc7enc PRIVATE -w)
endif()
maze_optimize_dependency(maze_bc7enc)

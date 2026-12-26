# What engine/model needs; not included with MAZE_ENABLE_3D=OFF. All three are
# private to that module.
#
#   maze::cgltf     reads the structure of glTF files
#   maze::meshopt   meshoptimizer: compressed meshes, tangents, levels of detail
#   maze::stb       stb_image: PNG, JPG and HDR
#
# Licences: cgltf, meshoptimizer and stb have the MIT licence.

maze_fetch(cgltf
    "${maze_github}/jkuhlmann/cgltf/archive/refs/tags/v1.15.tar.gz"
    84e352092e5cd6aab7f66de62ddb66beb5e6f18d412ca9d12950d7a55bfef25a
    LICENSE)
maze_fetch(meshoptimizer
    "${maze_github}/zeux/meshoptimizer/archive/refs/tags/v1.3.tar.gz"
    ca4f47d451201593904b9e3067fa54b65db94bc34ab5173864950862b748a145
    LICENSE.md)
maze_fetch(stb # has no releases
    "${maze_github}/nothings/stb/archive/21866938dc8288aec83f31bb02e655a0d3847cd7.tar.gz"
    53acae7521c3456309e5ca44a738819040e2c458b1a8e808d2950abbea5e146c
    LICENSE)

# Header only libraries: the code is compiled here, once, without our warnings.
set(model_sources "${PROJECT_BINARY_DIR}/model-libraries")
file(CONFIGURE OUTPUT "${model_sources}/cgltf.c" @ONLY CONTENT
"#define CGLTF_IMPLEMENTATION
#include \"cgltf.h\"
")
# Large blocks of memory are refused by the two functions in engine/model/src/image.cpp.
file(CONFIGURE OUTPUT "${model_sources}/stb_image.c" @ONLY CONTENT
"#include <stddef.h>
#include <stdlib.h>
void* maze_stb_malloc(size_t size);
void* maze_stb_realloc(void* block, size_t size);
#define STBI_MALLOC(size) maze_stb_malloc(size)
#define STBI_REALLOC(block, size) maze_stb_realloc(block, size)
#define STBI_FREE(block) free(block)
#define STB_IMAGE_IMPLEMENTATION
#include \"stb_image.h\"
")

add_library(maze_cgltf STATIC EXCLUDE_FROM_ALL "${model_sources}/cgltf.c")
target_include_directories(maze_cgltf SYSTEM PUBLIC "${cgltf_SOURCE_DIR}")

add_library(maze_stb STATIC EXCLUDE_FROM_ALL "${model_sources}/stb_image.c")
target_include_directories(maze_stb SYSTEM PUBLIC "${stb_SOURCE_DIR}")
target_compile_definitions(maze_stb PUBLIC
    STBI_NO_STDIO STBI_ONLY_PNG STBI_ONLY_JPEG STBI_ONLY_HDR STBI_MAX_DIMENSIONS=16384)

file(GLOB meshoptimizer_sources "${meshoptimizer_SOURCE_DIR}/src/*.cpp")
add_library(maze_meshopt STATIC EXCLUDE_FROM_ALL ${meshoptimizer_sources})
if(NOT MSVC)
    # The same levels of detail on x86-64 and ARM64, as in our own code.
    target_compile_options(maze_meshopt PRIVATE -ffp-contract=off)
endif()
target_include_directories(maze_meshopt SYSTEM PUBLIC "${meshoptimizer_SOURCE_DIR}/src")

foreach(library IN ITEMS cgltf stb meshopt)
    add_library(maze::${library} ALIAS maze_${library})
    if(MSVC)
        target_compile_options(maze_${library} PRIVATE /w)
        target_compile_definitions(maze_${library} PRIVATE _CRT_SECURE_NO_WARNINGS)
    else()
        target_compile_options(maze_${library} PRIVATE -w)
    endif()
    maze_optimize_dependency(maze_${library})
endforeach()

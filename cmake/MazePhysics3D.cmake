# Jolt Physics for engine/physics3d; not included with MAZE_ENABLE_3D=OFF.
#
#   maze::jolt      private to that module
#
# Download size: 19 MB. Licence: MIT.
#
# CROSS_PLATFORM_DETERMINISTIC makes results the same on every system and with
# every compiler, so that a recorded input file gives the same game everywhere.
# It forbids fused multiply-add, also in our own code that uses Jolt's headers. In a
# test with 1,000 boxes it cost about 5% of the time.
#
# SSE 4.2 is in every x86-64 processor since 2011. With AVX2, packages would not
# start on some computers, and that test was not faster.

maze_fetch(jolt
    "${maze_github}/jrouwe/JoltPhysics/archive/refs/tags/v5.7.0.tar.gz"
    9a0a405f2375dc4bd9f72486c56e1cbc7794c6a62e42fc48fadea45dfc93dacc
    LICENSE)
# Its CMake project is in a directory of its own.
set(jolt_project_SOURCE_DIR "${jolt_SOURCE_DIR}/Build")
set(jolt_project_BINARY_DIR "${jolt_BINARY_DIR}")
maze_add_dependency(jolt_project
    CROSS_PLATFORM_DETERMINISTIC=ON DOUBLE_PRECISION=OFF OBJECT_LAYER_BITS=32
    USE_SSE4_1=ON USE_SSE4_2=ON USE_AVX=OFF USE_AVX2=OFF USE_AVX512=OFF
    USE_LZCNT=OFF USE_TZCNT=OFF USE_F16C=OFF USE_FMADD=OFF
    CPP_RTTI_ENABLED=ON CPP_EXCEPTIONS_ENABLED=ON # as in our own code, which derives from its classes
    ENABLE_ALL_WARNINGS=OFF GENERATE_DEBUG_SYMBOLS=OFF INTERPROCEDURAL_OPTIMIZATION=OFF
    FLOATING_POINT_EXCEPTIONS_ENABLED=OFF ENABLE_OBJECT_STREAM=OFF ENABLE_INSTALL=OFF
    DEBUG_RENDERER_IN_DEBUG_AND_RELEASE=OFF PROFILER_IN_DEBUG_AND_RELEASE=OFF
    JPH_USE_DX12=OFF JPH_USE_VK=OFF JPH_USE_MTL=OFF JPH_USE_CPU_COMPUTE=OFF
    CMAKE_DISABLE_PRECOMPILE_HEADERS=ON) # ccache cannot cache them

add_library(maze_jolt INTERFACE)
add_library(maze::jolt ALIAS maze_jolt)
target_link_libraries(maze_jolt INTERFACE Jolt)
target_include_directories(maze_jolt SYSTEM INTERFACE "${jolt_SOURCE_DIR}")
if(MSVC)
    # Our structures with Jolt's aligned vectors in them have gaps, which is fine.
    target_compile_options(maze_jolt INTERFACE /wd4324)
else()
    target_compile_options(maze_jolt INTERFACE -ffp-contract=off)
endif()

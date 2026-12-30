cmake_minimum_required(VERSION 3.24...3.31)

project(Mazedorado
    VERSION 3.0.0
    DESCRIPTION "General purpose 2D and 3D game engine"
    LANGUAGES C CXX)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
    message(FATAL_ERROR "Build in a separate directory: cmake -B build")
endif()

option(MAZE_BUILD_EDITOR "Build the editor" ON)
option(MAZE_BUILD_TESTS "Build the tests" ON)
option(MAZE_ENABLE_3D "Build the 3D modules; needs a larger download" ON)
option(MAZE_WARNINGS_AS_ERRORS "Treat warnings in our own code as errors" OFF)

if(WIN32 AND MAZE_ENABLE_3D AND CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR
        "The Windows 3D build requires a 64-bit compiler. Open the x64 Native Tools "
        "Command Prompt for VS 2022 and configure again with --fresh "
        "(for example, cmake --fresh --preset release).")
endif()

get_property(maze_multi_config GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(NOT maze_multi_config AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Dependencies ask for old CMake versions; make them follow these policies too.
set(CMAKE_POLICY_DEFAULT_CMP0077 NEW) # option() respects normal variables
set(CMAKE_POLICY_DEFAULT_CMP0091 NEW) # CMAKE_MSVC_RUNTIME_LIBRARY
set(CMAKE_POLICY_DEFAULT_CMP0141 NEW) # CMAKE_MSVC_DEBUG_INFORMATION_FORMAT

if(MSVC)
    # Static runtime: packages run without the Visual C++ redistributable.
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    # Debug information inside the object files, which compiler caches need.
    set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "$<$<CONFIG:Debug,RelWithDebInfo>:Embedded>")
endif()

# Must be set before any target is created. 13.3 is the first macOS with a
# complete C++20 standard library.
if(APPLE AND NOT CMAKE_OSX_DEPLOYMENT_TARGET)
    set(CMAKE_OSX_DEPLOYMENT_TARGET 13.3)
endif()

list(APPEND CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake")
include(MazeDependencies)
include(MazeTargets)

add_subdirectory(engine)
if(MAZE_BUILD_EDITOR)
    add_subdirectory(editor)
endif()
if(MAZE_ENABLE_3D AND MAZE_BUILD_EDITOR) # needs Dear ImGui
    add_subdirectory(tools/gpu_demo)
endif()
if(MAZE_ENABLE_3D)
    add_subdirectory(tools/model_info)
endif()
if(MAZE_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

include(MazePackaging)

add_custom_target(format
    COMMAND "${CMAKE_COMMAND}" -DMODE=fix -P "${PROJECT_SOURCE_DIR}/cmake/Format.cmake"
    COMMENT "Formatting the source code"
    VERBATIM)

# Helpers for our own targets. Source files are found with a glob that is checked
# on every build, so adding a file never needs a CMake change.

add_library(maze_compile_options INTERFACE)
target_compile_features(maze_compile_options INTERFACE cxx_std_20)
target_compile_definitions(maze_compile_options INTERFACE MAZE_VERSION="${PROJECT_VERSION}")
if(MSVC)
    target_compile_options(maze_compile_options INTERFACE
        /W4 /utf-8 /permissive- /Zc:__cplusplus /Zc:preprocessor /bigobj)
    target_compile_definitions(maze_compile_options INTERFACE
        NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
else()
    # No fused multiply-add, which ARM64 compilers use on their own: it rounds differently, and a recorded game must give
    # the same result on every system.
    target_compile_options(maze_compile_options INTERFACE -ffp-contract=off)
    target_compile_options(maze_compile_options INTERFACE -Wall -Wextra)
    if(MINGW)
        target_compile_options(maze_compile_options INTERFACE -Wa,-mbig-obj)
    endif()
endif()
if(MAZE_WARNINGS_AS_ERRORS)
    target_compile_options(maze_compile_options INTERFACE
        $<IF:$<CXX_COMPILER_ID:MSVC>,/WX,-Werror>)
endif()

# maze_glob(<variable> <directory>): all C++ files below a directory.
function(maze_glob variable directory)
    file(GLOB_RECURSE files CONFIGURE_DEPENDS "${directory}/*.cpp" "${directory}/*.h" "${directory}/*.hpp" "${directory}/*.inl")
    set(${variable} "${files}" PARENT_SCOPE)
endfunction()

# maze_has_sources(<variable> <files...>): is there anything to compile?
function(maze_has_sources variable)
    list(FILTER ARGN INCLUDE REGEX "\\.cpp$")
    if(ARGN)
        set(${variable} TRUE PARENT_SCOPE)
    else()
        set(${variable} FALSE PARENT_SCOPE)
    endif()
endfunction()

# maze_add_module(<name> [PUBLIC targets...] [PRIVATE targets...])
#
# Library maze_<name> (alias maze::<name>) from engine/<name>/src. PUBLIC targets
# are used in the module's headers, PRIVATE ones only in its .cpp files. A module
# without sources becomes a header only library.
function(maze_add_module name)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "" "PUBLIC;PRIVATE")
    set(target maze_${name})
    set(directory "${CMAKE_CURRENT_SOURCE_DIR}/${name}")
    maze_glob(sources "${directory}/src")
    maze_glob(headers "${directory}/include")
    maze_has_sources(compiled ${sources})
    if(compiled)
        add_library(${target} STATIC ${sources} ${headers})
        target_include_directories(${target} PUBLIC "${directory}/include" PRIVATE "${directory}/src")
        target_link_libraries(${target} PUBLIC ${arg_PUBLIC} PRIVATE ${arg_PRIVATE} maze_compile_options)
        source_group(TREE "${directory}" FILES ${sources} ${headers})
    else()
        add_library(${target} INTERFACE)
        target_include_directories(${target} INTERFACE "${directory}/include")
        target_link_libraries(${target} INTERFACE ${arg_PUBLIC})
    endif()
    add_library(maze::${name} ALIAS ${target})
    set_property(TARGET ${target} PROPERTY MAZE_PRIVATE_LIBRARIES "${arg_PRIVATE}")
endfunction()

# maze_add_tests(<name> <library>)
#
# Test program maze_test_<name> from tests/<name>/, if that directory has sources.
# It can also use the private headers and libraries of the tested library. More arguments are passed to the program.
function(maze_add_tests name library)
    set(directory "${CMAKE_CURRENT_SOURCE_DIR}/${name}")
    maze_glob(sources "${directory}")
    maze_has_sources(compiled ${sources})
    if(NOT compiled OR NOT TARGET ${library})
        return()
    endif()
    set(target maze_test_${name})
    add_executable(${target} ${sources} "${CMAKE_CURRENT_SOURCE_DIR}/doctest_main.cpp")
    get_target_property(private_libraries ${library} MAZE_PRIVATE_LIBRARIES)
    if(NOT private_libraries)
        set(private_libraries "")
    endif()
    target_include_directories(${target} PRIVATE "${directory}" "${PROJECT_SOURCE_DIR}/engine/${name}/src")
    target_link_libraries(${target} PRIVATE
        ${library} ${private_libraries} maze::doctest maze_compile_options)
    target_compile_definitions(${target} PRIVATE
        MAZE_TEST_DATA_DIR="${directory}/data"
        MAZE_SAMPLES_DIR="${PROJECT_SOURCE_DIR}/samples")
    # Files written with a relative path end up in the build directory.
    set(work "${CMAKE_CURRENT_BINARY_DIR}/work/${name}")
    file(MAKE_DIRECTORY "${work}")
    add_test(NAME ${name} COMMAND ${target} ${ARGN} WORKING_DIRECTORY "${work}")
    set_tests_properties(${name} PROPERTIES
        TIMEOUT 300
        ENVIRONMENT "${maze_headless_environment}")
endfunction()

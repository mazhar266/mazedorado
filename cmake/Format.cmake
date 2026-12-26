# Runs clang-format on our C++ files.
#   cmake -P cmake/Format.cmake               check only, fails if a file differs
#   cmake -DMODE=fix -P cmake/Format.cmake    change the files

cmake_minimum_required(VERSION 3.24)

# Versions of clang-format disagree on details, so prefer the one that CI uses.
find_program(CLANG_FORMAT NAMES clang-format-18 clang-format REQUIRED)
execute_process(COMMAND "${CLANG_FORMAT}" --version OUTPUT_VARIABLE version OUTPUT_STRIP_TRAILING_WHITESPACE)
message(STATUS "${version}")
if(NOT version MATCHES "version 18\\.")
    message(WARNING "CI uses clang-format 18; another version can give different results.")
endif()

get_filename_component(root "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(files "")
foreach(directory IN ITEMS engine editor tests tools)
    file(GLOB_RECURSE found "${root}/${directory}/*.cpp" "${root}/${directory}/*.h" "${root}/${directory}/*.hpp" "${root}/${directory}/*.inl")
    list(APPEND files ${found})
endforeach()
if(NOT files)
    return()
endif()

if(MODE STREQUAL "fix")
    set(arguments -i)
else()
    set(arguments --dry-run --Werror)
endif()

# One call per file keeps the command line short enough for Windows.
set(failed 0)
foreach(file IN LISTS files)
    execute_process(COMMAND "${CLANG_FORMAT}" ${arguments} "${file}" RESULT_VARIABLE result)
    if(NOT result EQUAL 0)
        math(EXPR failed "${failed} + 1")
    endif()
endforeach()
if(failed GREATER 0)
    message(FATAL_ERROR "${failed} files need formatting. Run: cmake -DMODE=fix -P cmake/Format.cmake")
endif()

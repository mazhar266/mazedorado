# Runs one program and checks the result:
#   cmake -DDATA_DIR=<dir> [-DEXPECT=<text;...>] -P run.cmake -- <program> <arguments...>
#
# DATA_DIR is emptied first and used for saved games and the log, so that runs do
# not depend on each other or touch the saved games of a developer. The program
# must return 0, must not log an error, and must log every text in EXPECT.

cmake_minimum_required(VERSION 3.24)

set(command "")
set(found FALSE)
math(EXPR last "${CMAKE_ARGC} - 1")
foreach(i RANGE ${last})
    if(found)
        list(APPEND command "${CMAKE_ARGV${i}}")
    elseif(CMAKE_ARGV${i} STREQUAL "--")
        set(found TRUE)
    endif()
endforeach()
if(NOT command OR NOT DATA_DIR)
    message(FATAL_ERROR "DATA_DIR and a command after -- are required")
endif()

file(REMOVE_RECURSE "${DATA_DIR}")
file(MAKE_DIRECTORY "${DATA_DIR}")
set(ENV{MAZE_PREF_DIR} "${DATA_DIR}")
set(ENV{SDL_VIDEODRIVER} dummy)
set(ENV{SDL_AUDIODRIVER} dummy)

execute_process(COMMAND ${command}
    WORKING_DIRECTORY "${DATA_DIR}"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE output
    ECHO_OUTPUT_VARIABLE
    ECHO_ERROR_VARIABLE)

set(problems "")
if(NOT result STREQUAL "0")
    string(APPEND problems "\n  the program ended with: ${result}")
endif()
if(output MATCHES "\\[error\\]")
    string(APPEND problems "\n  the program logged an error")
endif()
foreach(text IN LISTS EXPECT)
    string(FIND "${output}" "${text}" position)
    if(position EQUAL -1)
        string(APPEND problems "\n  not in the log: ${text}")
    endif()
endforeach()
if(problems)
    message(FATAL_ERROR "Failed:${problems}")
endif()

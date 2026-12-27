# For the scripts here. `options` are the arguments after --.
set(options "")
set(found FALSE)
math(EXPR last "${CMAKE_ARGC} - 1")
foreach(i RANGE ${last})
    if(found)
        list(APPEND options "${CMAKE_ARGV${i}}")
    elseif(CMAKE_ARGV${i} STREQUAL "--")
        set(found TRUE)
    endif()
endforeach()
file(REMOVE_RECURSE "${WORK_DIR}")
file(MAKE_DIRECTORY "${WORK_DIR}")
set(ENV{SDL_AUDIODRIVER} dummy)
set(ENV{MAZE_GPU_VALIDATION} 1) # every mistake is an error in the log

macro(run_player environment project)
    file(REMOVE_RECURSE "${WORK_DIR}/pref")
    file(MAKE_DIRECTORY "${WORK_DIR}/pref")
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env "MAZE_PREF_DIR=${WORK_DIR}/pref" ${environment}
            "${PLAYER}" "${project}" ${ARGN}
        WORKING_DIRECTORY "${WORK_DIR}"
        RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
    message("${output}")
endmacro()

# Prints the line that CI looks for. Ends the script if there is no device and that is allowed.
macro(run_3d project)
    run_player("SDL_VIDEODRIVER=dummy" "${project}" ${ARGN})
    if(output MATCHES "3D graphics could not be started: ([^\n]*)")
        set(reason "${CMAKE_MATCH_1}")
        execute_process(COMMAND "${CMAKE_COMMAND}" -E echo "gpu tests: skipped, ${reason}")
        if("$ENV{MAZE_GPU_TESTS}" STREQUAL "require")
            message(FATAL_ERROR "MAZE_GPU_TESTS=require, but there is no device")
        endif()
        return()
    endif()
    if(output MATCHES "3D graphics: ([^\n]*) on ([^\n,]*)")
        execute_process(COMMAND "${CMAKE_COMMAND}" -E echo "gpu tests: device ${CMAKE_MATCH_1} (${CMAKE_MATCH_2})")
    endif()
    if(NOT result STREQUAL "0" OR output MATCHES "\\[error\\]")
        message(FATAL_ERROR "The program ended with ${result} or logged an error")
    endif()
endmacro()

function(compare expected actual)
    execute_process(COMMAND "${COMPARE}" "${expected}" "${actual}" difference.png
        WORKING_DIRECTORY "${WORK_DIR}"
        RESULT_VARIABLE compared OUTPUT_VARIABLE comparison ERROR_VARIABLE comparison)
    message("${comparison}")
    if(NOT compared STREQUAL "0")
        message(FATAL_ERROR "The pictures are different, see ${WORK_DIR}")
    endif()
endfunction()

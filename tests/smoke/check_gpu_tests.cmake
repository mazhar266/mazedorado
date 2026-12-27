# For CI, after ctest: did the GPU tests really use a device?
#   cmake -DBUILD_DIR=<dir> -P check_gpu_tests.cmake
#
# Every test program that needs a GPU (label "gpu") prints one of these lines:
#   gpu tests: device <name>
#   gpu tests: skipped, <reason>
# With the environment variable MAZE_GPU_TESTS=require, this script fails if one was skipped or did not say
# anything. Without it, a skipped test is a warning on the page of the run. A build without 3D has no such tests.

cmake_minimum_required(VERSION 3.24)

file(STRINGS "${BUILD_DIR}/CMakeCache.txt" option REGEX "^MAZE_ENABLE_3D:")
if(option MATCHES "=(OFF|0|NO|FALSE)$")
    if(EXISTS "${BUILD_DIR}/_deps/nri-src")
        message(FATAL_ERROR "MAZE_ENABLE_3D is OFF, but the build downloaded libraries for 3D")
    endif()
    message(STATUS "Built without 3D: there are no GPU tests")
    return()
endif()

# Before the next call of ctest, which starts a new log.
file(READ "${BUILD_DIR}/Testing/Temporary/LastTest.log" log)
execute_process(COMMAND "${CMAKE_CTEST_COMMAND}" -N -L "^gpu$"
    WORKING_DIRECTORY "${BUILD_DIR}" OUTPUT_VARIABLE listed RESULT_VARIABLE result)
string(REGEX MATCHALL "Test +#[0-9]+: [^\n]+" tests "${listed}")

set(problems "")
if(NOT result STREQUAL "0" OR NOT tests)
    set(problems "there is no test with the label gpu")
endif()
foreach(test IN LISTS tests)
    string(REGEX REPLACE "^Test +#[0-9]+: " "" name "${test}")
    # The log has "<n>/<m> Test: <name>" before the output of each test.
    string(FIND "${log}" " Test: ${name}\n" begin)
    if(begin EQUAL -1)
        list(APPEND problems "${name} did not run")
        continue()
    endif()
    string(SUBSTRING "${log}" ${begin} -1 output)
    string(FIND "${output}" "\"${name}\" end time:" end)
    string(SUBSTRING "${output}" 0 ${end} output)
    if(output MATCHES "\ngpu tests: skipped, ([^\n]*)")
        list(APPEND problems "${name} was skipped: ${CMAKE_MATCH_1}")
    elseif(output MATCHES "\ngpu tests: device ([^\n]*)")
        message(STATUS "${name}: ${CMAKE_MATCH_1}")
        list(APPEND devices "${name}: ${CMAKE_MATCH_1}")
    else()
        list(APPEND problems "${name} does not say whether it used a device")
    endif()
endforeach()

if(DEFINED ENV{GITHUB_STEP_SUMMARY})
    file(APPEND "$ENV{GITHUB_STEP_SUMMARY}" "### GPU tests\n\n")
    foreach(line IN LISTS devices problems)
        file(APPEND "$ENV{GITHUB_STEP_SUMMARY}" "- ${line}\n")
    endforeach()
endif()
foreach(problem IN LISTS problems)
    if("$ENV{MAZE_GPU_TESTS}" STREQUAL "require")
        message(SEND_ERROR "${problem}")
    else()
        execute_process(COMMAND "${CMAKE_COMMAND}" -E echo "::warning title=GPU tests::${problem}")
    endif()
endforeach()

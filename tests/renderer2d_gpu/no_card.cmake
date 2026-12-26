# A 3D project on a computer without a usable graphics card: exit code 1 and the reason in the log.
#   cmake -DPLAYER=<program> -DWORK_DIR=<dir> -DPROJECT=<dir> -P no_card.cmake
cmake_minimum_required(VERSION 3.24)
file(MAKE_DIRECTORY "${WORK_DIR}")
set(ENV{MAZE_PREF_DIR} "${WORK_DIR}")
set(ENV{SDL_VIDEODRIVER} dummy)
set(ENV{SDL_AUDIODRIVER} dummy)
set(ENV{MAZE_GPU_ADAPTER} "a card that nobody has")
execute_process(COMMAND "${PLAYER}" "${PROJECT}" --frames 1 --hidden
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
message("${output}")
if(NOT result STREQUAL "1" OR NOT output MATCHES "3D graphics could not be started: no graphics device")
    message(FATAL_ERROR "Expected exit code 1 and the reason, but the exit code was ${result}")
endif()

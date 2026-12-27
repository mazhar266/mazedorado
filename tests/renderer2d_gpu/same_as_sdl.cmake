# Plays a version 2 project twice, with SDL_Renderer on the graphics card and, as a 3D project, with the renderer on
# engine/gpu. Both pictures must be the same. SDL's software renderer is no measure here: it rounds positions.
#   xvfb-run cmake -DPLAYER=<program> -DWORK_DIR=<dir> -DPROJECT=<dir> -DCOMPARE=<program> -P same_as_sdl.cmake
#         -- <options of the player...>
cmake_minimum_required(VERSION 3.24)
include("${CMAKE_CURRENT_LIST_DIR}/common.cmake")

file(COPY "${PROJECT}/" DESTINATION "${WORK_DIR}/project")
file(READ "${WORK_DIR}/project/project.json" json)
string(JSON json SET "${json}" version 2)
string(JSON json SET "${json}" dimension "\"3d\"")
file(WRITE "${WORK_DIR}/project/project.json" "${json}")

run_3d("${WORK_DIR}/project" --hidden --screenshot gpu.png ${options})
run_player("SDL_VIDEODRIVER=x11;SDL_RENDER_DRIVER=vulkan" "${PROJECT}" --hidden --screenshot sdl.png ${options})
if(NOT result STREQUAL "0" OR NOT output MATCHES "renderer: vulkan")
    message(FATAL_ERROR "SDL_Renderer did not run")
endif()
compare(sdl.png gpu.png)

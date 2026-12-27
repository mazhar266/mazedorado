# Downloads and builds all dependencies as static libraries. Every archive has a
# fixed version and checksum. Nothing has to be installed, except the development
# files of the display and audio systems on Linux (see README.md).
#
# Targets for the rest of the project:
#   SDL3::SDL3  SDL3_image::SDL3_image  SDL3_ttf::SDL3_ttf  SDL3_mixer::SDL3_mixer
#   maze::harfbuzz  maze::sheenbidi  maze::unibreak
#   box2d::box2d  maze::json  maze::sol2  maze::imgui  maze::doctest
#   maze::nri (only with MAZE_ENABLE_3D, see MazeGpu.cmake)

include(FetchContent)

set(maze_licences "") # "name=file" pairs, installed by MazePackaging.cmake

# Only downloads: SOURCE_SUBDIR points to a directory that does not exist, so
# FetchContent does not add the project and we choose how to add it.
macro(maze_fetch name url sha256 licence)
    FetchContent_Declare(${name}
        URL "${url}"
        URL_HASH SHA256=${sha256}
        SOURCE_SUBDIR maze-download-only
        ${ARGN})
    FetchContent_MakeAvailable(${name})
    list(APPEND maze_licences "${name}=${${name}_SOURCE_DIR}/${licence}")
endmacro()

# Adds a downloaded project. A function, so that settings made for one
# dependency (such as BUILD_SHARED_LIBS) do not reach our own targets.
function(maze_add_dependency name)
    foreach(setting IN LISTS ARGN)
        string(REPLACE "=" ";" setting "${setting}")
        list(GET setting 0 key)
        list(GET setting 1 value)
        set(${key} ${value})
    endforeach()
    set(BUILD_SHARED_LIBS OFF)
    set(BUILD_TESTING OFF)
    # Optimize libraries in debug builds too: software rendering is very slow
    # otherwise. MSVC does not allow this together with its debug checks.
    if(NOT MSVC)
        string(APPEND CMAKE_C_FLAGS_DEBUG " -O2")
        string(APPEND CMAKE_CXX_FLAGS_DEBUG " -O2")
    endif()
    set(system "")
    if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.25)
        set(system SYSTEM) # no warnings from their headers
    endif()
    add_subdirectory("${${name}_SOURCE_DIR}" "${${name}_BINARY_DIR}" EXCLUDE_FROM_ALL ${system})
endfunction()

# The same optimization for libraries that we build with our own rules.
function(maze_optimize_dependency target)
    if(NOT MSVC)
        target_compile_options(${target} PRIVATE $<$<CONFIG:Debug>:-O2>)
    endif()
endfunction()

set(maze_github "https://github.com")

# --- SDL ---------------------------------------------------------------------

maze_fetch(sdl3
    "${maze_github}/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz"
    60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427
    LICENSE.txt)
maze_add_dependency(sdl3
    SDL_SHARED=OFF SDL_STATIC=ON SDL_TEST_LIBRARY=OFF SDL_TESTS=OFF SDL_EXAMPLES=OFF
    SDL_INSTALL=OFF SDL_UNINSTALL=OFF
    CMAKE_DISABLE_PRECOMPILE_HEADERS=ON) # ccache cannot cache them
# The inner loops of SDL's software renderer lose 20 % of their speed at some addresses. Without this line, any change of
# ours can move them there.
target_compile_options(SDL3-static PRIVATE $<$<C_COMPILER_ID:GNU,Clang,AppleClang>:-falign-functions=64>)

# PNG and JPG are decoded by the bundled stb_image; no other library is needed.
maze_fetch(sdl3_image
    "${maze_github}/libsdl-org/SDL_image/releases/download/release-3.4.10/SDL3_image-3.4.10.tar.gz"
    081f583c499b34e0b573d84b7e13cdb6f74328eb35510e1a38504f22a20f7ebb
    LICENSE.txt)
maze_add_dependency(sdl3_image
    SDLIMAGE_INSTALL=OFF SDLIMAGE_SAMPLES=OFF SDLIMAGE_TESTS=OFF
    SDLIMAGE_VENDORED=OFF SDLIMAGE_DEPS_SHARED=OFF SDLIMAGE_STRICT=ON
    SDLIMAGE_BACKEND_STB=ON SDLIMAGE_BACKEND_WIC=OFF SDLIMAGE_BACKEND_IMAGEIO=OFF
    SDLIMAGE_PNG=ON SDLIMAGE_PNG_LIBPNG=OFF SDLIMAGE_JPG=ON SDLIMAGE_BMP=ON
    SDLIMAGE_ANI=OFF SDLIMAGE_AVIF=OFF SDLIMAGE_GIF=OFF SDLIMAGE_JXL=OFF SDLIMAGE_LBM=OFF
    SDLIMAGE_PCX=OFF SDLIMAGE_PNM=OFF SDLIMAGE_QOI=OFF SDLIMAGE_SVG=OFF SDLIMAGE_TGA=OFF
    SDLIMAGE_TIF=OFF SDLIMAGE_WEBP=OFF SDLIMAGE_XCF=OFF SDLIMAGE_XPM=OFF SDLIMAGE_XV=OFF)

# SDL_ttf needs FreeType. Release archives do not contain it, so put the exact
# commit that SDL_ttf 3.2.2 uses where its build expects it.
maze_fetch(sdl3_ttf
    "${maze_github}/libsdl-org/SDL_ttf/releases/download/release-3.2.2/SDL3_ttf-3.2.2.tar.gz"
    63547d58d0185c833213885b635a2c0548201cc8f301e6587c0be1a67e1e045d
    LICENSE.txt)
maze_fetch(freetype
    "${maze_github}/libsdl-org/freetype/archive/9973564cfa63763a3e4ac67c09147899539b1e07.tar.gz"
    026a05a49d114a1235d2926f4c03a9330e4b1a6efe7c217ec9607904c32907d4
    docs/FTL.TXT
    SOURCE_DIR "${sdl3_ttf_SOURCE_DIR}/external/freetype")
maze_add_dependency(sdl3_ttf
    SDLTTF_INSTALL=OFF SDLTTF_SAMPLES=OFF SDLTTF_VENDORED=ON
    SDLTTF_HARFBUZZ=OFF SDLTTF_PLUTOSVG=OFF)

# The decoders for OGG Vorbis, MP3 and FLAC are bundled; no other library is needed.
maze_fetch(sdl3_mixer
    "${maze_github}/libsdl-org/SDL_mixer/releases/download/release-3.2.6/SDL3_mixer-3.2.6.tar.gz"
    21ae2d101350e0aae075383c01a51aa5a66f18bf87181fd83df1707926b50569
    LICENSE.txt)
maze_add_dependency(sdl3_mixer
    SDLMIXER_INSTALL=OFF SDLMIXER_TESTS=OFF SDLMIXER_EXAMPLES=OFF
    SDLMIXER_VENDORED=OFF SDLMIXER_DEPS_SHARED=OFF SDLMIXER_STRICT=ON
    SDLMIXER_WAVE=ON SDLMIXER_VORBIS_STB=ON
    SDLMIXER_MP3=ON SDLMIXER_MP3_DRMP3=ON SDLMIXER_MP3_MPG123=OFF
    SDLMIXER_FLAC=ON SDLMIXER_FLAC_DRFLAC=ON SDLMIXER_FLAC_LIBFLAC=OFF
    SDLMIXER_VORBIS_VORBISFILE=OFF SDLMIXER_VORBIS_TREMOR=OFF
    SDLMIXER_AIFF=OFF SDLMIXER_VOC=OFF SDLMIXER_AU=OFF SDLMIXER_GME=OFF
    SDLMIXER_MOD=OFF SDLMIXER_MIDI=OFF SDLMIXER_OPUS=OFF SDLMIXER_WAVPACK=OFF)

# --- Unicode text ------------------------------------------------------------
# render2d shapes text itself with these three, so SDL_ttf does not need HarfBuzz.

set(THREADS_PREFER_PTHREAD_FLAG ON)
find_package(Threads REQUIRED)

# Shaping. One source file includes the whole library; without extra defines it
# uses no other library and no system font code. Our fonts come from memory.
maze_fetch(harfbuzz
    "${maze_github}/harfbuzz/harfbuzz/releases/download/15.2.0/harfbuzz-15.2.0.tar.xz"
    e2ec49090744383cdbe7df808c1cedaafba06a97be8dc4211fe546ba585f12cb
    COPYING)
add_library(maze_harfbuzz STATIC EXCLUDE_FROM_ALL "${harfbuzz_SOURCE_DIR}/src/harfbuzz.cc")
add_library(maze::harfbuzz ALIAS maze_harfbuzz)
target_include_directories(maze_harfbuzz SYSTEM PUBLIC "${harfbuzz_SOURCE_DIR}/src")
target_compile_definitions(maze_harfbuzz PRIVATE
    HB_NO_GETENV HB_NO_SETLOCALE HB_NO_MMAP HB_NO_OPEN HB_DISABLE_DEPRECATED)
if(MSVC)
    target_compile_options(maze_harfbuzz PRIVATE /bigobj /utf-8)
    target_compile_definitions(maze_harfbuzz PRIVATE NOMINMAX)
elseif(MINGW)
    target_compile_options(maze_harfbuzz PRIVATE -Wa,-mbig-obj)
endif()
target_link_libraries(maze_harfbuzz PRIVATE Threads::Threads)
maze_optimize_dependency(maze_harfbuzz)

# Mixed left-to-right and right-to-left text, and the script of every character.
maze_fetch(sheenbidi
    "${maze_github}/Tehreer/SheenBidi/archive/refs/tags/v3.1.0.tar.gz"
    623545ee563622f60e87a8bdb9c4ae708d979416dcaad10d497ac06c5cd5dac1
    LICENSE)
list(APPEND maze_licences "sheenbidi-notice=${sheenbidi_SOURCE_DIR}/NOTICE")
add_library(maze_sheenbidi STATIC EXCLUDE_FROM_ALL "${sheenbidi_SOURCE_DIR}/Source/SheenBidi.c")
add_library(maze::sheenbidi ALIAS maze_sheenbidi)
target_include_directories(maze_sheenbidi
    SYSTEM PUBLIC "${sheenbidi_SOURCE_DIR}/Headers"
    PRIVATE "${sheenbidi_SOURCE_DIR}/Source")
target_compile_definitions(maze_sheenbidi PRIVATE SB_CONFIG_UNITY)
target_link_libraries(maze_sheenbidi PRIVATE Threads::Threads)
maze_optimize_dependency(maze_sheenbidi)

# Where a line may break, and which characters belong together.
maze_fetch(unibreak
    "${maze_github}/adah1972/libunibreak/releases/download/libunibreak_8_0_1/libunibreak-8.0.1.tar.gz"
    ac0dcc96c395bc86ff7f86f6b91d8b45bc8c39db775f3f1e73f947a11520737b
    LICENCE)
set(unibreak_sources
    unibreakbase.c unibreakdef.c linebreak.c linebreakdata.c linebreakdef.c
    eastasianwidthdef.c emojidef.c graphemebreak.c wordbreak.c)
list(TRANSFORM unibreak_sources PREPEND "${unibreak_SOURCE_DIR}/src/")
add_library(maze_unibreak STATIC EXCLUDE_FROM_ALL ${unibreak_sources})
add_library(maze::unibreak ALIAS maze_unibreak)
target_include_directories(maze_unibreak SYSTEM PUBLIC "${unibreak_SOURCE_DIR}/src")
maze_optimize_dependency(maze_unibreak)

# --- Physics -----------------------------------------------------------------

maze_fetch(box2d
    "${maze_github}/erincatto/box2d/archive/refs/tags/v3.1.1.tar.gz"
    fb6ef914b50f4312d7d921a600eabc12318bb3c55a0b8c0b90608fa4488ef2e4
    LICENSE)
maze_add_dependency(box2d)

# --- JSON --------------------------------------------------------------------

maze_fetch(nlohmann_json
    "${maze_github}/nlohmann/json/releases/download/v3.12.0/json.tar.xz"
    42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa
    LICENSE.MIT)
add_library(maze_json INTERFACE)
add_library(maze::json ALIAS maze_json)
target_include_directories(maze_json SYSTEM INTERFACE "${nlohmann_json_SOURCE_DIR}/include")

# --- Lua and sol2 ------------------------------------------------------------

maze_fetch(lua
    "${maze_github}/lua/lua/archive/refs/tags/v5.4.9.tar.gz"
    76def9b3b100e029bfbe37c985d869d0ed993a0cf1a157df282d6dcd9d6a4e15
    lua.h) # the licence text is at the end of lua.h
file(GLOB lua_sources "${lua_SOURCE_DIR}/*.c")
# lua.c is the command line program, onelua.c includes all other files and
# ltests.c is only for testing Lua itself.
list(FILTER lua_sources EXCLUDE REGEX "/(lua|onelua|ltests)\\.c$")
add_library(maze_lua STATIC EXCLUDE_FROM_ALL ${lua_sources})
if(UNIX)
    target_compile_definitions(maze_lua PRIVATE LUA_USE_POSIX)
    target_link_libraries(maze_lua PUBLIC m)
endif()
maze_optimize_dependency(maze_lua)
# The Git archive has no lua.hpp, which sol2 includes.
file(CONFIGURE OUTPUT "${PROJECT_BINARY_DIR}/lua-include/lua.hpp" @ONLY CONTENT
"extern \"C\" {
#include \"lua.h\"
#include \"lualib.h\"
#include \"lauxlib.h\"
}
")
target_include_directories(maze_lua SYSTEM PUBLIC
    "${lua_SOURCE_DIR}" "${PROJECT_BINARY_DIR}/lua-include")

# Header only. Its own CMake project is not used because it downloads another Lua.
maze_fetch(sol2
    "${maze_github}/ThePhD/sol2/archive/refs/tags/v3.5.0.tar.gz"
    86c0f6d2836b184a250fc2907091c076bf53c9603dd291eaebade36cc342e13c
    LICENSE.txt
    PATCH_COMMAND "${CMAKE_COMMAND}" -P "${CMAKE_CURRENT_LIST_DIR}/PatchSol2.cmake")
add_library(maze_sol2 INTERFACE)
add_library(maze::sol2 ALIAS maze_sol2)
target_include_directories(maze_sol2 SYSTEM INTERFACE "${sol2_SOURCE_DIR}/include")
target_compile_definitions(maze_sol2 INTERFACE
    SOL_ALL_SAFETIES_ON=1
    SOL_PRINT_ERRORS=0) # errors are reported through our own log
target_link_libraries(maze_sol2 INTERFACE maze_lua)

# --- 3D ----------------------------------------------------------------------

if(MAZE_ENABLE_3D)
    include(MazeGpu)
    include(MazeShaders)
    include(MazeModel)
    include(MazeTextures)
    include(MazePhysics3D)
endif()

# --- Dear ImGui --------------------------------------------------------------

if(MAZE_BUILD_EDITOR)
    maze_fetch(imgui
        "${maze_github}/ocornut/imgui/archive/refs/tags/v1.93.1-docking.tar.gz"
        055a0b9023905e7ad9c0852706a7b19ca4cc8a34e56f4b25732edb9d8efda961
        LICENSE.txt)
    add_library(maze_imgui STATIC EXCLUDE_FROM_ALL
        "${imgui_SOURCE_DIR}/imgui.cpp"
        "${imgui_SOURCE_DIR}/imgui_demo.cpp"
        "${imgui_SOURCE_DIR}/imgui_draw.cpp"
        "${imgui_SOURCE_DIR}/imgui_tables.cpp"
        "${imgui_SOURCE_DIR}/imgui_widgets.cpp"
        "${imgui_SOURCE_DIR}/misc/cpp/imgui_stdlib.cpp"
        "${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp"
        "${imgui_SOURCE_DIR}/backends/imgui_impl_sdlrenderer3.cpp")
    add_library(maze::imgui ALIAS maze_imgui)
    target_include_directories(maze_imgui SYSTEM PUBLIC
        "${imgui_SOURCE_DIR}" "${imgui_SOURCE_DIR}/backends" "${imgui_SOURCE_DIR}/misc/cpp")
    # Characters above U+FFFF: emoji and rare Chinese characters.
    target_compile_definitions(maze_imgui PUBLIC IMGUI_USE_WCHAR32)
    target_link_libraries(maze_imgui PUBLIC SDL3::SDL3)
endif()

# --- doctest -----------------------------------------------------------------

if(MAZE_BUILD_TESTS)
    maze_fetch(doctest
        "${maze_github}/doctest/doctest/archive/refs/tags/v2.5.3.tar.gz"
        174ebc4e769928959614789c5b4e9c3d0a0f81a62bb608756b127bfebfb21331
        LICENSE.txt)
    list(POP_BACK maze_licences) # not part of any package
    add_library(maze_doctest INTERFACE)
    add_library(maze::doctest ALIAS maze_doctest)
    target_include_directories(maze_doctest SYSTEM INTERFACE "${doctest_SOURCE_DIR}")
endif()

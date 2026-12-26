# cpack makes one archive with the player, the editor and the samples. Nothing has
# to be installed on the player's machine: all libraries are linked statically.

foreach(program IN ITEMS maze_player maze_editor maze_gpu_demo)
    if(TARGET ${program})
        install(TARGETS ${program} RUNTIME DESTINATION .)
    endif()
endforeach()
if(APPLE AND MAZE_ENABLE_3D)
    # Loaded at run time from the directory of the program; only 3D games use it.
    install(FILES "${maze_moltenvk_directory}/libMoltenVK.dylib" DESTINATION .)
endif()
if(IS_DIRECTORY "${PROJECT_SOURCE_DIR}/samples")
    # Without the recorded input for tests. Only at the top of a game: it may have files with the same names further down.
    install(DIRECTORY samples DESTINATION .
        REGEX "/samples/[^/]+/smoke\\.json$" EXCLUDE
        REGEX "/samples/[^/]+/tests$" EXCLUDE)
endif()
install(DIRECTORY docs/ DESTINATION docs PATTERN "plan.md" EXCLUDE)
install(FILES README.md LICENSE DESTINATION .)

if(TARGET maze_editor)
    # These fonts are part of the editor program.
    install(FILES editor/src/ui/fonts/OFL.txt DESTINATION licenses RENAME editor-fonts.txt)
endif()
foreach(entry IN LISTS maze_licences)
    string(REPLACE "=" ";" entry "${entry}")
    list(GET entry 0 name)
    list(GET entry 1 file)
    install(FILES "${file}" DESTINATION licenses RENAME "${name}.txt")
endforeach()

if(WIN32)
    set(CPACK_GENERATOR ZIP)
    set(system windows)
elseif(APPLE)
    set(CPACK_GENERATOR TGZ)
    set(system macos)
else()
    set(CPACK_GENERATOR TGZ)
    string(TOLOWER "${CMAKE_SYSTEM_NAME}" system)
endif()
string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" processor)
if(processor STREQUAL "amd64")
    set(processor x86_64)
endif()
set(CPACK_PACKAGE_NAME mazedorado)
set(CPACK_PACKAGE_VENDOR "Mazhar Ahmed")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_FILE_NAME "mazedorado-${PROJECT_VERSION}-${system}-${processor}")
set(CPACK_STRIP_FILES ON)
include(CPack)

# maze_add_shaders(<target> <file.slang> ENTRIES <function>:<stage>... [INCLUDES <directories>...])
#
# Compiles Slang shaders during the build and embeds them in <target>. No shader
# file and no compiler is needed when the program runs. For "sky.slang":
#
#   #include "shaders/sky.hpp"
#   maze::shaders::sky::vertexMain    // a maze::gpu::ShaderCode
#
# Stages: vertex fragment compute amplification mesh. Entries of the same file
# share one header. Changes to imported and included files are noticed. All
# resources in a file need different registers, also if no entry uses both.
#
# Every shader becomes SPIR-V (Vulkan, MoltenVK) and, for MSVC builds on Windows,
# DXIL (Direct3D 12). The binding rules are in engine/gpu/include/maze/gpu/types.hpp.

# Matrices are column-major and structures have the same layout in SPIR-V as in
# DXIL, so C++ needs one structure for both.
set(maze_slang_options
    -matrix-layout-column-major
    -warnings-as-errors all
    -warnings-disable 41012) # "profile implicitly upgraded": the pipeline checks what the adapter can do
# SPIR-V has one number space per set where HLSL has four kinds of registers.
# gpu::Device passes the same shifts to NRI. They must not be used for DXIL.
set(maze_slang_spirv_options
    -target spirv -profile spirv_1_5
    -fvk-use-dx-layout -fvk-use-entrypoint-name -fvk-use-dx-position-w
    -fvk-s-shift 0 all -fvk-b-shift 32 all -fvk-u-shift 64 all -fvk-t-shift 128 all)
# Shader model 6.2 runs on every card with Direct3D 12 that is still in use. Only mesh shaders need 6.5.
set(maze_slang_dxil_options -target dxil)

# Names that Slang, Vulkan and Direct3D allow but Metal does not: MoltenVK keeps the names of variables, and a Mac then
# refuses the shader. Found here on every system, not only on a Mac. "half x" as a type is allowed, "bool half" is not.
file(GLOB_RECURSE maze_shader_sources CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/engine/*.slang"
    "${PROJECT_SOURCE_DIR}/editor/*.slang" "${PROJECT_SOURCE_DIR}/tests/*.slang")
foreach(shader IN LISTS maze_shader_sources)
    file(READ "${shader}" text)
    string(REGEX REPLACE "//[^\n]*" "" text "${text}")
    if(text MATCHES "[A-Za-z0-9_>][ \t]+(half|char|uchar|short|ushort|long|ulong|bfloat)[ \t]*[=;,):[]")
        message(FATAL_ERROR "${shader}: \"${CMAKE_MATCH_0}\": ${CMAKE_MATCH_1} is a type in Metal, use another name")
    endif()
endforeach()

function(maze_add_shaders target source)
    cmake_parse_arguments(PARSE_ARGV 2 arg "" "" "ENTRIES;INCLUDES")
    get_filename_component(source "${source}" ABSOLUTE)
    get_filename_component(name "${source}" NAME_WE)
    set(directory "${CMAKE_CURRENT_BINARY_DIR}/${target}_shaders")
    file(MAKE_DIRECTORY "${directory}/shaders")

    set(includes "")
    foreach(include IN LISTS arg_INCLUDES)
        get_filename_component(include "${include}" ABSOLUTE)
        list(APPEND includes -I "${include}")
    endforeach()

    set(declarations "")
    set(definitions "")
    set(files "")
    foreach(entry IN LISTS arg_ENTRIES)
        if(NOT entry MATCHES "^([A-Za-z0-9_]+):(vertex|fragment|compute|amplification|mesh)$")
            message(FATAL_ERROR "maze_add_shaders: expected <function>:<stage>, got '${entry}'")
        endif()
        set(function "${CMAKE_MATCH_1}")
        set(stage "${CMAKE_MATCH_2}")
        string(SUBSTRING "${stage}" 0 1 first)
        string(SUBSTRING "${stage}" 1 -1 rest)
        string(TOUPPER "${first}" first)
        string(APPEND declarations "extern const gpu::ShaderCode ${function};\n")

        set(output "${directory}/${name}.${function}.spirv.h")
        add_custom_command(OUTPUT "${output}"
            COMMAND "${maze_slangc}" "${source}" -entry ${function} -stage ${stage}
                ${maze_slang_options} ${maze_slang_spirv_options} ${includes}
                -source-embed-style u32 -source-embed-name ${name}_${function}_spirv
                -depfile "${output}.d" -o "${output}"
            COMMAND "${CMAKE_COMMAND}" -E touch "${output}" # slangc leaves an unchanged file alone
            DEPENDS "${source}" "${maze_slangc}"
            DEPFILE "${output}.d"
            COMMENT "Compiling shader ${name}.slang ${function} to SPIR-V"
            VERBATIM)
        list(APPEND files "${output}")
        set(includes_text "#include \"${output}\"\n")
        set(dxil "{}")

        if(maze_gpu_d3d12)
            set(profile sm_6_2)
            if(stage MATCHES "^(amplification|mesh)$")
                set(profile sm_6_5)
            endif()
            # Every pass must round a position in the same way, see engine/gpu/src/spirv.hpp. Slang drops "precise".
            set(strict "")
            if(stage STREQUAL "vertex")
                set(strict -Xdxc -Gis)
            endif()
            set(output "${directory}/${name}.${function}.dxil.h")
            add_custom_command(OUTPUT "${output}"
                COMMAND "${maze_slangc}" "${source}" -entry ${function} -stage ${stage}
                    ${maze_slang_options} ${maze_slang_dxil_options} -profile ${profile} ${strict} ${includes}
                    -dxc-path "${MAZE_DXC_DIRECTORY}"
                    -source-embed-style u8 -source-embed-name ${name}_${function}_dxil
                    -depfile "${output}.d" -o "${output}"
                COMMAND "${CMAKE_COMMAND}" -E touch "${output}"
                DEPENDS "${source}" "${maze_slangc}"
                DEPFILE "${output}.d"
                COMMENT "Compiling shader ${name}.slang ${function} to DXIL"
                VERBATIM)
            list(APPEND files "${output}")
            string(APPEND includes_text "#include \"${output}\"\n")
            set(dxil "std::as_bytes(std::span(${name}_${function}_dxil))")
        endif()
        string(APPEND definitions
            "namespace {\n${includes_text}}\n"
            "const maze::gpu::ShaderCode maze::shaders::${name}::${function}{\n"
            "    maze::gpu::ShaderStage::${first}${rest}, \"${function}\",\n"
            "    std::as_bytes(std::span(${name}_${function}_spirv)), ${dxil}};\n")
    endforeach()

    set(header "${directory}/shaders/${name}.hpp")
    set(code "${directory}/${name}.cpp")
    file(CONFIGURE OUTPUT "${header}" @ONLY CONTENT
"#pragma once
// Generated by maze_add_shaders from ${name}.slang.
#include \"maze/gpu/types.hpp\"

namespace maze::shaders::${name} {
${declarations}}
")
    file(CONFIGURE OUTPUT "${code}" @ONLY CONTENT
"// Generated by maze_add_shaders from ${name}.slang.
#include \"shaders/${name}.hpp\"

#include <stdint.h>

${definitions}")
    target_sources(${target} PRIVATE "${code}" "${header}" ${files} "${source}")
    set_source_files_properties("${source}" PROPERTIES HEADER_FILE_ONLY ON)
    target_include_directories(${target} PRIVATE "${directory}")
endfunction()

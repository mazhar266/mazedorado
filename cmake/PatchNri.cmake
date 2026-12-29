# Run in the NRI source directory after the download.
#
# Windows: NRI adds its own empty versions of the opacity micromap structures when
# a constant is missing in d3d12.h. Newer versions of the Windows SDK 10.0.26100
# have the structures but not the constant. MazeGpu.cmake tests for the structures.
#
# Also Windows: the memory allocator gives every small buffer a memory block of its
# own if the driver has no "tight alignment". A block can take 4 MB (measured with
# WARP), so a scene with 2000 small buffers needed 8 GB. Now they share blocks.
#
# macOS:
#
# We ship MoltenVK next to the program and load it directly, without the Vulkan
# loader, so that players have nothing to install. NRI 192 expects the loader:
#   - it opens "libvulkan.1.dylib", and
#   - it always asks for VK_KHR_portability_enumeration. That is an extension of
#     the loader, which MoltenVK does not have, so creating an instance fails.
# "@rpath" is resolved with the run path of the program: the download directory
# for a build, the directory of the program for a package (MazeGpu.cmake).

function(replace_once file old new)
    file(READ "${file}" text)
    string(FIND "${text}" "${old}" found)
    if(found EQUAL -1)
        string(FIND "${text}" "${new}" done)
        if(done EQUAL -1)
            message(FATAL_ERROR "PatchNri: ${file} does not contain the expected text; check the NRI version")
        endif()
        return()
    endif()
    string(REPLACE "${old}" "${new}" text "${text}")
    file(WRITE "${file}" "${text}")
endfunction()

replace_once(Source/Shared/SharedExternal.h
    "\"libvulkan.1.dylib\""
    "\"@rpath/libMoltenVK.dylib\"")
replace_once(Source/Creation/Creation.cpp
    "#    ifdef __APPLE__\n    std::array<const char*, 2> instanceExtensions"
    "#    if 0 // patched: no Vulkan loader\n    std::array<const char*, 2> instanceExtensions")
replace_once(Source/VK/DeviceVK.hpp
    "    desiredInstanceExts.push_back(VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME);\n"
    "    // patched: no Vulkan loader\n")
replace_once(Source/VK/DeviceVK.hpp
    "#ifdef __APPLE__\n    instanceCreateInfo.flags ="
    "#if 0 // patched: no Vulkan loader\n    instanceCreateInfo.flags =")
replace_once(Source/D3D12/SharedD3D12.h
    "BYTE_ALIGNMENT 128\n\nstruct D3D12_RAYTRACING_GEOMETRY_OMM_LINKAGE_DESC {\n    bool unused;\n};\n\nstruct D3D12_RAYTRACING_OPACITY_MICROMAP_HISTOGRAM_ENTRY {\n    bool unused;\n};\n#endif"
    "BYTE_ALIGNMENT 128\n#    ifndef MAZE_D3D12_HAS_MICROMAPS // patched\nstruct D3D12_RAYTRACING_GEOMETRY_OMM_LINKAGE_DESC {\n    bool unused;\n};\n\nstruct D3D12_RAYTRACING_OPACITY_MICROMAP_HISTOGRAM_ENTRY {\n    bool unused;\n};\n#    endif\n#endif")
replace_once(Source/D3D12/DeviceD3D12.hpp
    "| (m_TightAlignmentTier != 0 ? D3D12MA::ALLOCATOR_FLAG_DONT_PREFER_SMALL_BUFFERS_COMMITTED : 0)"
    "| D3D12MA::ALLOCATOR_FLAG_DONT_PREFER_SMALL_BUFFERS_COMMITTED // patched: always")

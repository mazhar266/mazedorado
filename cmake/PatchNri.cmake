# Run in the NRI source directory after the download. macOS only matters here.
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

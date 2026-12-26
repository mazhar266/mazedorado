# What only the 3D part needs; not included with MAZE_ENABLE_3D=OFF.
#
#   maze::nri       the graphics interface below engine/gpu, private to that module
#   maze_slangc     path of the shader compiler, used by MazeShaders.cmake
#
# Download sizes: NRI, Vulkan headers and the memory allocators about 6 MB; Slang
# 28 to 65 MB, depending on the system; MoltenVK 60 MB, macOS only.
#
# Licences: NRI, VMA and D3D12MA have the MIT licence; Vulkan-Headers and MoltenVK
# Apache-2.0; Slang Apache-2.0 with LLVM exception. Slang only runs during the
# build and is not part of a package.

# --- NRI ---------------------------------------------------------------------
# NRI's own CMake project needs CMake 3.30 and downloads without checksums, so we
# build it with our own rules: every backend is one source file that includes the
# rest. No option for a vendor SDK is set (NVAPI, AGS, NGX, FFX, XeSS, NIS), and
# neither are the Agility SDK and NVTX.
#
# Without the Agility SDK, Direct3D 12 comes from the Windows SDK and the system.
# That costs enhanced barriers and the newest shader models, and saves shipping
# D3D12Core.dll with its separate Microsoft licence.

maze_fetch(nri
    "${maze_github}/NVIDIA-RTX/NRI/archive/refs/tags/v192.tar.gz"
    d1c8fbf99e49d8b50c52d4b537621ba1a739e2d642b94c957941175ea79c2dec
    LICENSE.txt
    PATCH_COMMAND "${CMAKE_COMMAND}" -P "${CMAKE_CURRENT_LIST_DIR}/PatchNri.cmake")
maze_fetch(vulkan_headers
    "${maze_github}/KhronosGroup/Vulkan-Headers/archive/refs/tags/v1.4.368.tar.gz"
    5c5c6f64fcce28a24cc934143a048707af036a858e4ed11d7f71fe016006ecda
    LICENSES/Apache-2.0.txt)
maze_fetch(vma # the commit that NRI 192 uses
    "${maze_github}/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator/archive/0f1a757da579831283413295cc7f3b47eb521c77.tar.gz"
    5e72cb8b7f788cb5c9ae8195936fcbb3f4e9a0b14cdf9abb05e472891e9098cf
    LICENSE.txt)

add_library(maze_nri STATIC EXCLUDE_FROM_ALL
    "${nri_SOURCE_DIR}/Source/Creation/Creation.cpp"
    "${nri_SOURCE_DIR}/Source/Shared/Shared.cpp"
    "${nri_SOURCE_DIR}/Source/Validation/ImplVal.cpp"
    "${nri_SOURCE_DIR}/Source/VK/ImplVK.cpp")
add_library(maze::nri ALIAS maze_nri)
target_compile_features(maze_nri PRIVATE cxx_std_17)
target_include_directories(maze_nri
    SYSTEM PUBLIC "${nri_SOURCE_DIR}/Include" "${vulkan_headers_SOURCE_DIR}/include"
    PRIVATE "${nri_SOURCE_DIR}/Source/Shared" "${vma_SOURCE_DIR}/include")
target_compile_definitions(maze_nri PRIVATE
    WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS
    NRI_STATIC_LIBRARY=1
    NRI_ENABLE_VK_SUPPORT=1
    NRI_ENABLE_VALIDATION_SUPPORT=1
    NRI_ENABLE_DEBUG_NAMES_AND_ANNOTATIONS=1
    NRI_TIMEOUT_FENCE=60000u) # software drivers on busy machines need more than 5 seconds
target_link_libraries(maze_nri PRIVATE ${CMAKE_DL_LIBS})
if(MSVC)
    target_compile_options(maze_nri PRIVATE /w /bigobj)
else()
    target_compile_options(maze_nri PRIVATE -w -fvisibility=hidden)
endif()
maze_optimize_dependency(maze_nri)

# Only for one file: elsewhere, names from the window systems clash with NRI's.
set(window_systems "")
if(WIN32)
    set(window_systems VK_USE_PLATFORM_WIN32_KHR)
elseif(APPLE)
    set(window_systems VK_USE_PLATFORM_METAL_EXT VK_ENABLE_BETA_EXTENSIONS)
else()
    # The same development files that SDL needs for its window systems.
    find_path(MAZE_XLIB_HEADERS "X11/Xlib.h")
    find_path(MAZE_WAYLAND_HEADERS "wayland-client.h")
    mark_as_advanced(MAZE_XLIB_HEADERS MAZE_WAYLAND_HEADERS)
    if(MAZE_XLIB_HEADERS)
        list(APPEND window_systems VK_USE_PLATFORM_XLIB_KHR)
        target_compile_definitions(maze_nri PRIVATE NRI_ENABLE_XLIB_SUPPORT=1)
        target_include_directories(maze_nri SYSTEM PRIVATE "${MAZE_XLIB_HEADERS}")
    endif()
    if(MAZE_WAYLAND_HEADERS)
        list(APPEND window_systems VK_USE_PLATFORM_WAYLAND_KHR)
        target_compile_definitions(maze_nri PRIVATE NRI_ENABLE_WAYLAND_SUPPORT=1)
        target_include_directories(maze_nri SYSTEM PRIVATE "${MAZE_WAYLAND_HEADERS}")
    endif()
    if(NOT MAZE_XLIB_HEADERS AND NOT MAZE_WAYLAND_HEADERS)
        message(WARNING "No X11 or Wayland headers: 3D works only without a window")
    endif()
endif()
set_source_files_properties("${nri_SOURCE_DIR}/Source/VK/ImplVK.cpp" PROPERTIES
    COMPILE_DEFINITIONS "${window_systems}")

# MinGW has no complete Direct3D 12 headers and no shader compiler for it.
set(maze_gpu_d3d12 OFF)
if(WIN32 AND MSVC)
    set(maze_gpu_d3d12 ON)
    maze_fetch(d3d12ma # the commit that NRI 192 uses
        "${maze_github}/GPUOpen-LibrariesAndSDKs/D3D12MemoryAllocator/archive/600949266be004553f74c9ef809384380a9d44cf.tar.gz"
        3d120fcf1b8d481b956eeae8377486fa1c0b5f726a78a2db1b566cf45ece6061
        LICENSE.txt)
    target_sources(maze_nri PRIVATE "${nri_SOURCE_DIR}/Source/D3D12/ImplD3D12.cpp")
    target_include_directories(maze_nri PRIVATE "${d3d12ma_SOURCE_DIR}/include" "${d3d12ma_SOURCE_DIR}/src")
    target_compile_definitions(maze_nri PRIVATE
        NRI_ENABLE_D3D12_SUPPORT=1 NRI_AGILITY_SDK_VERSION_MAJOR=D3D12_SDK_VERSION)
    target_link_libraries(maze_nri PRIVATE d3d12 dxgi dxguid)
    include(CheckCXXSourceCompiles)
    check_cxx_source_compiles("#include <d3d12.h>
        int main() { return (int)sizeof(D3D12_RAYTRACING_OPACITY_MICROMAP_HISTOGRAM_ENTRY); }" maze_d3d12_has_micromaps)
    if(maze_d3d12_has_micromaps)
        target_compile_definitions(maze_nri PRIVATE MAZE_D3D12_HAS_MICROMAPS)
    endif()
endif()

# --- MoltenVK ----------------------------------------------------------------
# Vulkan on top of Metal, for macOS 12 and newer. A dynamic library, because NRI
# loads Vulkan at run time. Programs find it through their run path.

if(APPLE)
    maze_fetch(moltenvk
        "${maze_github}/KhronosGroup/MoltenVK/releases/download/v1.4.2/MoltenVK-macos.tar"
        f95765a6229cb7b915990a2890ce12ebe36a730b021545d3d52ae69ce4c4024e
        LICENSE)
    set(maze_moltenvk_directory "${moltenvk_SOURCE_DIR}/MoltenVK/dynamic/dylib/macOS")
    # Archives with one top directory are unpacked without it; accept both.
    if(NOT EXISTS "${maze_moltenvk_directory}/libMoltenVK.dylib")
        set(maze_moltenvk_directory "${moltenvk_SOURCE_DIR}/dynamic/dylib/macOS")
    endif()
    if(NOT EXISTS "${maze_moltenvk_directory}/libMoltenVK.dylib")
        message(FATAL_ERROR "libMoltenVK.dylib is not where it is expected in ${moltenvk_SOURCE_DIR}")
    endif()
    # For all programs that are defined after this point.
    list(APPEND CMAKE_BUILD_RPATH "${maze_moltenvk_directory}")
    list(APPEND CMAKE_INSTALL_RPATH "@executable_path")
endif()

# --- Slang -------------------------------------------------------------------

string(TOLOWER "${CMAKE_HOST_SYSTEM_PROCESSOR}" processor)
if(processor MATCHES "^(aarch64|arm64)$")
    set(processor aarch64)
else()
    set(processor x86_64)
endif()
if(CMAKE_HOST_WIN32)
    set(slang_archive "windows-${processor}.zip")
elseif(CMAKE_HOST_APPLE)
    set(slang_archive "macos-${processor}.tar.gz")
elseif(processor STREQUAL "x86_64")
    # Also runs on old systems, and comes without LLVM: 30 instead of 84 MB.
    set(slang_archive "linux-x86_64-glibc-2.27.tar.gz")
else()
    set(slang_archive "linux-aarch64.tar.gz")
endif()
set(slang_hash_windows-x86_64.zip fb138ece3d9d67ecd34006a19cd08e60e089e3bbe2fab6949f6ae7f09bada757)
set(slang_hash_windows-aarch64.zip 0f4e74481824491232c5c58b7c73a88893436747ff17436f89f7772686bea05c)
set(slang_hash_macos-x86_64.tar.gz dab1be5481d2cba650f731d48a93b25d3aee818393504a2be705a413465f90e0)
set(slang_hash_macos-aarch64.tar.gz e32ec16326f23a1fe707d8006c185497f74e85075645ecf87c628d7d7b1f362f)
set(slang_hash_linux-x86_64-glibc-2.27.tar.gz 350ed550bc6f6628b76165aa68159deca4345a22ec68abfed328f7f3739fbe92)
set(slang_hash_linux-aarch64.tar.gz baed51d976d78514d89d1715cc5a6420ac1b4374d909c3f4326558cd5dd3d830)

maze_fetch(slang
    "${maze_github}/shader-slang/slang/releases/download/v2026.24.2/slang-2026.24.2-${slang_archive}"
    ${slang_hash_${slang_archive}}
    LICENSE)
list(POP_BACK maze_licences) # not part of any package
set(maze_slangc "${slang_SOURCE_DIR}/bin/slangc")
if(CMAKE_HOST_WIN32)
    string(APPEND maze_slangc ".exe")
endif()

# Slang makes DXIL (Direct3D 12) with Microsoft's dxcompiler.dll, which is not in
# its archives. The Windows SDK, which MSVC needs anyway, has it together with
# dxil.dll for signing, so there is no other download and no other licence.
if(maze_gpu_d3d12 AND NOT MAZE_DXC_DIRECTORY)
    if(processor STREQUAL "aarch64")
        set(dxc_processor arm64)
    else()
        set(dxc_processor x64)
    endif()
    get_filename_component(windows_kits
        "[HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Windows Kits\\Installed Roots;KitsRoot10]" ABSOLUTE)
    set(candidates "")
    foreach(root IN ITEMS "$ENV{WindowsSdkDir}" "${windows_kits}")
        if(root)
            file(TO_CMAKE_PATH "${root}" root)
            file(GLOB found "${root}/bin/10.*/${dxc_processor}/dxcompiler.dll")
            list(APPEND candidates ${found})
        endif()
    endforeach()
    if(NOT candidates)
        message(FATAL_ERROR "No dxcompiler.dll in the Windows SDK. Install the Windows 10 or 11 SDK, "
            "set MAZE_DXC_DIRECTORY to the directory of dxcompiler.dll and dxil.dll, or use -DMAZE_ENABLE_3D=OFF")
    endif()
    list(SORT candidates COMPARE NATURAL ORDER DESCENDING)
    list(GET candidates 0 dxc)
    get_filename_component(dxc "${dxc}" DIRECTORY)
    set(MAZE_DXC_DIRECTORY "${dxc}" CACHE PATH "Directory of dxcompiler.dll and dxil.dll")
    message(STATUS "DirectX shader compiler: ${MAZE_DXC_DIRECTORY}")
endif()

# The shaders of the 3D scene renderer. Included at the end of engine/CMakeLists.txt.
set(scene_shaders "${PROJECT_SOURCE_DIR}/engine/render3d/shaders/scene")
maze_add_shaders(maze_render3d "${scene_shaders}/scene.slang"
    ENTRIES depthVertex:vertex depthSkinnedVertex:vertex
            depthMaskVertex:vertex depthMaskSkinnedVertex:vertex depthMaskFragment:fragment
            clearVertex:vertex motionVertex:vertex motionSkinnedVertex:vertex motionFragment:fragment
            motionMaskVertex:vertex motionMaskSkinnedVertex:vertex motionMaskFragment:fragment
            litVertex:vertex litSkinnedVertex:vertex litFragment:fragment litMaskFragment:fragment
            skyVertex:vertex skyFragment:fragment)
maze_add_shaders(maze_render3d "${scene_shaders}/light_grid.slang" ENTRIES cullLights:compute)
maze_add_shaders(maze_render3d "${scene_shaders}/sky_light.slang"
    ENTRIES specularMain:compute diffuseMain:compute tableMain:compute)
maze_add_shaders(maze_render3d "${scene_shaders}/occlusion.slang" ENTRIES occlusionMain:compute smoothMain:compute)
maze_add_shaders(maze_render3d "${scene_shaders}/post.slang"
    ENTRIES fullscreenVertex:vertex temporalFragment:fragment bloomDownFragment:fragment bloomUpFragment:fragment
            showFragment:fragment encodeFragment:fragment smoothEdgesFragment:fragment)
maze_add_shaders(maze_render3d "${scene_shaders}/lines.slang" ENTRIES lineVertex:vertex lineFragment:fragment)
maze_add_shaders(maze_render3d "${scene_shaders}/particles.slang"
    ENTRIES particleVertex:vertex particleFragment:fragment)
maze_add_shaders(maze_render3d "${scene_shaders}/cull.slang" ENTRIES cullMain:compute)

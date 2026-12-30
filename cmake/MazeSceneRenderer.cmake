# The shaders of the 3D scene renderer. Included at the end of engine/CMakeLists.txt.
set(scene_shaders "${PROJECT_SOURCE_DIR}/engine/render3d/shaders/scene")
maze_add_shaders(maze_render3d "${scene_shaders}/scene.slang"
    ENTRIES depthVertex:vertex depthSkinnedVertex:vertex
            depthMaskVertex:vertex depthMaskSkinnedVertex:vertex depthMaskFragment:fragment
            depthWindVertex:vertex depthMaskWindVertex:vertex shadowMaskFragment:fragment
            motionWindVertex:vertex motionMaskWindVertex:vertex litWindVertex:vertex
            richFragment:fragment richMaskFragment:fragment richSurfaceFragment:fragment
            richMaskSurfaceFragment:fragment groundFragment:fragment groundSurfaceFragment:fragment
            wetFragment:fragment wetMaskFragment:fragment wetSurfaceFragment:fragment
            wetMaskSurfaceFragment:fragment leavesMaskFragment:fragment leavesMaskSurfaceFragment:fragment
            decalVertex:vertex decalFragment:fragment decalSurfaceFragment:fragment
            clearVertex:vertex motionVertex:vertex motionSkinnedVertex:vertex motionFragment:fragment
            motionMaskVertex:vertex motionMaskSkinnedVertex:vertex motionMaskFragment:fragment
            litVertex:vertex litSkinnedVertex:vertex litFragment:fragment litMaskFragment:fragment
            litSurfaceFragment:fragment litMaskSurfaceFragment:fragment
            skyVertex:vertex skyFragment:fragment skySurfaceFragment:fragment)
maze_add_shaders(maze_render3d "${scene_shaders}/light_grid.slang" ENTRIES cullLights:compute)
maze_add_shaders(maze_render3d "${scene_shaders}/sky_light.slang"
    ENTRIES specularMain:compute diffuseMain:compute tableMain:compute)
maze_add_shaders(maze_render3d "${scene_shaders}/occlusion.slang" ENTRIES occlusionMain:compute smoothMain:compute)
maze_add_shaders(maze_render3d "${scene_shaders}/post.slang"
    ENTRIES fullscreenVertex:vertex temporalFragment:fragment upscaleFragment:fragment bloomDownFragment:fragment
            bloomUpFragment:fragment showFragment:fragment encodeFragment:fragment smoothEdgesFragment:fragment)
maze_add_shaders(maze_render3d "${scene_shaders}/lines.slang" ENTRIES lineVertex:vertex lineFragment:fragment)
maze_add_shaders(maze_render3d "${scene_shaders}/particles.slang"
    ENTRIES particleVertex:vertex particleFragment:fragment)
maze_add_shaders(maze_render3d "${scene_shaders}/below_water.slang" ENTRIES copyMain:compute)
maze_add_shaders(maze_render3d "${scene_shaders}/water.slang"
    ENTRIES waterVertex:vertex waterFragment:fragment waterMotionFragment:fragment)
maze_add_shaders(maze_render3d "${scene_shaders}/cull.slang" ENTRIES cullMain:compute)
maze_add_shaders(maze_render3d "${scene_shaders}/volume.slang" ENTRIES fogLight:compute fogSum:compute)
maze_add_shaders(maze_render3d "${scene_shaders}/levels.slang" ENTRIES levelMain:compute)
maze_add_shaders(maze_render3d "${scene_shaders}/reflections.slang"
    ENTRIES searchMain:compute decideMain:compute traceMain:compute calmMain:compute applyVertex:vertex applyFragment:fragment)
maze_add_shaders(maze_render3d "${scene_shaders}/near_light.slang"
    ENTRIES depthsMain:compute lastMain:compute glowMain:compute calmMain:compute shadeMain:compute openMain:compute
            calmOpenMain:compute shadeOpenMain:compute)
maze_add_shaders(maze_render3d "${scene_shaders}/camera.slang"
    ENTRIES lensPrepareMain:compute lensTilesMain:compute lensBlurMain:compute lensFillMain:compute
            lensApplyMain:compute motionTilesMain:compute motionBlurMain:compute exposureCountMain:compute
            exposureMain:compute)
maze_add_shaders(maze_render3d "${scene_shaders}/cloud_shapes.slang" ENTRIES shapesMain:compute)

#pragma once
#include "scene_support.hpp"

namespace maze::test3d {

// One scene with everything that the renderer can do: a walled yard in the evening with a low sun, rows of balls with
// different materials, textured floor and walls, a fence with holes, glass, glowing signs, a bending rod with a skeleton,
// a spot light and a point light with shadows and many small lights, light fog and a sky. All of it is made here, by
// code; no files.
void build_demo(World& world);
// The skeleton of the rod; it moves with `time` in seconds.
std::vector<Mat4> rod_pose(float time);

}  // namespace maze::test3d

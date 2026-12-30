#pragma once
// The wind of the component Weather as numbers, for everything that moves in it outside of the renderer: springs, flags,
// smoke. Plants move by the same formula on the graphics card (shaders/scene/wind.slang; both must agree).
#include "maze/core/math3d.hpp"

namespace maze {

class Registry;

// Plain values: a copy can be read by any thread. It belongs to the time after the last `advance`.
struct WindField {
    Vec3 direction{0.0f, 0.0f, -1.0f};  // where it blows to; level, length 1
    float speed = 0.0f;  // metres per second, on average
    float gusts = 0.0f;  // 0 to 1: how much the speed changes from place to place
    float gust_size = 15.0f;  // metres from one gust to the next
    // How far the gusts have travelled, so that they do not jump when the speed or the direction changes.
    Vec3 travelled;
    double time = 0.0;  // seconds of all steps

    // Once in every step, on the main thread: reads the first Weather, without one the defaults of the component.
    void advance(const Registry& registry, float dt);
};

// 0 to 1: how strong the gust is at this place. 0.5 on average.
float wind_gust(const WindField& field, Vec3 position);
// Metres per second. Changes over a few metres and seconds, and is steady in between: no noise.
Vec3 wind_at(const WindField& field, Vec3 position);

}  // namespace maze

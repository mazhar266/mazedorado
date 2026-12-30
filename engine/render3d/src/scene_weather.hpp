#pragma once
// Wind, rain and wetness of the component Weather, and what bends plants, as constants for the shaders.
#include <vector>

#include "maze/ecs/registry.hpp"
#include "maze/render3d/components.hpp"
#include "maze/render3d/wind.hpp"
#include "scene_shared.hpp"

namespace maze::scene {

class WeatherState {
public:
    void step(const Registry& registry, float dt);
    void clear();
    const WindField& wind() const { return now_; }
    // Of all steps so far, `alpha` between the last two.
    double seconds(float alpha) const { return before_.time + (now_.time - before_.time) * static_cast<double>(alpha); }
    // For one picture between the last two steps. `noise_shift`: see weather.slang; not used in the first picture.
    WeatherConstants constants(const Registry& registry, Vec3 camera, float alpha, float noise_shift);
    void forget() { bent_.clear(), drawn_ = false; }  // the last picture

private:
    WindField before_, now_;  // the last two steps
    struct Bent {
        Entity entity;
        Vec4 place;
    };
    std::vector<Bent> bent_;  // in the last picture
    WindConstants last_;
    bool drawn_ = false;
};

}  // namespace maze::scene

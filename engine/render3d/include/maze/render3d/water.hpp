#pragma once
// The surface of the component Water as numbers: how high it stands at a place, for boats and swimmers. The picture uses
// the same waves (shaders/scene/water.slang; both must agree). The same scene and the same time give the same numbers on
// every system.
#include <array>
#include <optional>

#include "maze/core/math3d.hpp"
#include "maze/ecs/entity.hpp"

namespace maze {

class Registry;
struct Water;

// The waves of one Water at one time.
struct WaterWaves {
    struct Wave {
        float x = 0, z = 0;  // direction * 2 pi / length
        float phase = 0;
        float height = 0;
    };
    static constexpr std::size_t kCount = 6;
    std::array<Wave, kCount> waves;

    float height(float x, float z) const;  // metres above the level surface
    Vec3 normal(float x, float z) const;
};
// `seconds`: of all steps since the scene began, SceneRenderer3D::seconds.
WaterWaves water_waves(const Water& water, double seconds);

struct WaterSurface {
    Entity entity;
    float height = 0;  // y in the world
    Vec3 normal{0, 1, 0};
    Vec3 flow;  // metres per second
};
// The highest water above or below this place, whatever lies between; none if there is no water at its x and z.
std::optional<WaterSurface> water_at(const Registry& registry, Vec3 position, double seconds);

}  // namespace maze

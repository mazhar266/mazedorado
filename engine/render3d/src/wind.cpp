#include "maze/render3d/wind.hpp"

#include <algorithm>
#include <cmath>

#include "maze/ecs/registry.hpp"
#include "maze/render3d/components.hpp"

namespace maze {

void WindField::advance(const Registry& registry, float dt) {
    Weather weather;
    if (const Entity e = registry.view<Weather>().first()) weather = registry.get<Weather>(e);
    const float angle = to_radians(weather.wind_direction);
    direction = {-std::sin(angle), 0.0f, -std::cos(angle)};
    speed = std::max(weather.wind_speed, 0.0f);
    gusts = std::clamp(weather.wind_gusts, 0.0f, 1.0f);
    gust_size = std::max(weather.gust_size, 0.1f);
    time += static_cast<double>(dt);
    travelled += direction * (speed * dt);
}

// Two waves that run with the wind, bent so that no straight front is seen.
float wind_gust(const WindField& field, Vec3 position) {
    const Vec3 p = position - field.travelled;
    const float turn = 2.0f * kPi / field.gust_size;
    const float along = dot(p, field.direction) * turn;
    const float across = (p.x * field.direction.z - p.z * field.direction.x) * turn;
    const float large = std::sin(along + 1.3f * std::sin(across * 0.43f + 0.7f) + 0.8f * std::sin(along * 0.31f));
    const float small = std::sin(along * 2.3f + across * 0.9f + 1.9f * std::sin(across * 0.61f));
    return 0.5f + 0.35f * large + 0.15f * small;
}

Vec3 wind_at(const WindField& field, Vec3 position) {
    return field.direction * (field.speed * (1.0f + field.gusts * (2.0f * wind_gust(field, position) - 1.0f)));
}

}  // namespace maze

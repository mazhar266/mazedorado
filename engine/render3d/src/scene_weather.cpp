#include "scene_weather.hpp"

#include <algorithm>
#include <cmath>

#include "maze/ecs/hierarchy.hpp"

namespace maze::scene {

void WeatherState::step(const Registry& registry, float dt) {
    before_ = now_;
    now_.advance(registry, dt);
    if (before_.speed == 0.0f && before_.time == 0.0) before_ = now_;
}

void WeatherState::clear() {
    before_ = now_ = {};
    forget();
}

WeatherConstants WeatherState::constants(const Registry& registry, Vec3 camera, float alpha, float noise_shift) {
    WeatherConstants c;
    // Before the first step the component is asked directly, for pictures of a scene that stands still.
    if (now_.time == 0.0) {
        now_.advance(registry, 0.0f);
        before_ = now_;
    }
    c.wind.direction = now_.direction;
    c.wind.speed = lerp(before_.speed, now_.speed, alpha);
    c.wind.gusts = lerp(before_.gusts, now_.gusts, alpha);
    c.wind.travelled = lerp(before_.travelled, now_.travelled, alpha);
    c.wind.turn = 2.0f * kPi / now_.gust_size;
    c.wind.time = static_cast<float>(seconds(alpha));
    c.wind_before = drawn_ ? last_ : c.wind;
    last_ = c.wind;

    struct Found {
        Bent bent;
        float strength;
        float distance;
    };
    std::vector<Found> found;
    registry.view<PlantBender>().each([&](Entity e, const PlantBender& bender) {
        if (bender.radius <= 0.0f || bender.strength <= 0.0f) return;
        const Vec3 p = interpolated_pose(registry, e, alpha).position;
        found.push_back({{e, {p.x, p.y, p.z, bender.radius}}, bender.strength, length(p - camera)});
    });
    std::ranges::sort(found, [](const Found& a, const Found& b) {
        return a.distance != b.distance ? a.distance < b.distance : a.bent.entity.index < b.bent.entity.index;
    });
    if (found.size() > kMaxBenders) found.resize(kMaxBenders);
    c.bender_count = static_cast<std::uint32_t>(found.size());
    for (std::size_t i = 0; i < found.size(); ++i) {
        c.benders[i] = found[i].bent.place;
        c.bender_strength[i] = found[i].strength;
        const auto old = std::ranges::find(bent_, found[i].bent.entity, &Bent::entity);
        c.benders_before[i] = old != bent_.end() ? old->place : c.benders[i];
    }
    bent_.clear();
    for (const Found& f : found)
        bent_.push_back(f.bent);

    if (const Entity e = registry.view<Weather>().first()) {
        const Weather& w = registry.get<Weather>(e);
        c.wetness = std::clamp(w.wetness, 0.0f, 1.0f);
        c.puddles = std::clamp(w.puddles, 0.0f, 1.0f);
        c.rain = std::clamp(w.rain, 0.0f, 1.0f);
    }
    c.noise_shift = drawn_ ? noise_shift : -1.0f;
    drawn_ = true;
    return c;
}

}  // namespace maze::scene

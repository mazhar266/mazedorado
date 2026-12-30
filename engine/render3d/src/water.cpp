#include "maze/render3d/water.hpp"

#include <algorithm>
#include <cmath>

#include "maze/ecs/hierarchy.hpp"
#include "maze/ecs/registry.hpp"
#include "maze/render3d/components.hpp"

namespace maze {
namespace {

constexpr double kTurn = 6.283185307179586;

// The functions of the standard library differ in the last digits from system to system; boats would drift apart.
double sine(double x) {
    x -= kTurn * std::floor(x / kTurn + 0.5);  // -pi to pi
    if (x > kTurn * 0.25) x = kTurn * 0.5 - x;
    if (x < -kTurn * 0.25) x = -kTurn * 0.5 - x;
    const double s = x * x;
    return x * (1.0 + s * (-1.0 / 6.0 + s * (1.0 / 120.0 + s * (-1.0 / 5040.0 + s * (1.0 / 362880.0)))));
}
double cosine(double x) { return sine(x + kTurn * 0.25); }

struct Kind {
    float turn;  // degrees away from the direction of the water
    float length;  // part of the longest
    float height;  // share
    double phase;
};
constexpr std::array<Kind, WaterWaves::kCount> kKinds{{{0.0f, 1.0f, 1.0f, 0.0},
                                                       {31.0f, 0.73f, 0.62f, 1.7},
                                                       {-36.0f, 0.58f, 0.5f, 4.1},
                                                       {58.0f, 0.41f, 0.3f, 2.9},
                                                       {-52.0f, 0.31f, 0.22f, 5.3},
                                                       {14.0f, 0.22f, 0.14f, 0.8}}};
constexpr float kShares = 1.0f + 0.62f + 0.5f + 0.3f + 0.22f + 0.14f;

}  // namespace

WaterWaves water_waves(const Water& water, double seconds) {
    WaterWaves result;
    for (std::size_t i = 0; i < kKinds.size(); ++i) {
        const Kind& kind = kKinds[i];
        const double angle =
            (static_cast<double>(water.wave_direction) + static_cast<double>(kind.turn)) * kTurn / 360.0;
        const double number =
            kTurn / (static_cast<double>(std::max(water.wave_length, 0.01f)) * static_cast<double>(kind.length));
        const double x = -sine(angle) * number, z = -cosine(angle) * number;
        // Long waves are faster, as in deep water. A river takes them along.
        const double speed = std::sqrt(9.81 * number) * static_cast<double>(water.wave_speed) +
                             x * static_cast<double>(water.flow.x) + z * static_cast<double>(water.flow.y);
        const double turns = (kind.phase - speed * seconds) / kTurn;
        result.waves[i] = {static_cast<float>(x), static_cast<float>(z),
                           static_cast<float>((turns - std::floor(turns)) * kTurn),
                           std::max(water.wave_height, 0.0f) * 0.5f * kind.height / kShares};
    }
    return result;
}

float WaterWaves::height(float x, float z) const {
    double sum = 0;
    for (const Wave& w : waves) {
        const double c = cosine(static_cast<double>(w.x) * static_cast<double>(x) +
                                static_cast<double>(w.z) * static_cast<double>(z) + static_cast<double>(w.phase));
        sum += static_cast<double>(w.height) * (c + 0.3 * (2.0 * c * c - 1.0));
    }
    return static_cast<float>(sum);
}

Vec3 WaterWaves::normal(float x, float z) const {
    double slope_x = 0, slope_z = 0;
    for (const Wave& w : waves) {
        const double angle = static_cast<double>(w.x) * static_cast<double>(x) +
                             static_cast<double>(w.z) * static_cast<double>(z) + static_cast<double>(w.phase);
        const double s = sine(angle), c = cosine(angle);
        const double steep = static_cast<double>(w.height) * (s + 1.2 * s * c);
        slope_x -= static_cast<double>(w.x) * steep;
        slope_z -= static_cast<double>(w.z) * steep;
    }
    return normalize(Vec3{-static_cast<float>(slope_x), 1.0f, -static_cast<float>(slope_z)});
}

std::optional<WaterSurface> water_at(const Registry& registry, Vec3 position, double seconds) {
    std::optional<WaterSurface> best;
    registry.view<Water>().each([&](Entity e, const Water& water) {
        const Pose pose = world_pose(registry, e);
        const Vec3 along = rotate(pose.rotation, {1, 0, 0});
        const Vec3 axis = normalize(Vec3{along.x, 0, along.z}, {1, 0, 0});
        const Vec3 away = position - pose.position;
        const float x = away.x * axis.x + away.z * axis.z, z = away.z * axis.x - away.x * axis.z;
        if (std::abs(x) > std::abs(water.size.x * pose.scale.x) * 0.5f ||
            std::abs(z) > std::abs(water.size.y * pose.scale.z) * 0.5f)
            return;
        const WaterWaves waves = water_waves(water, seconds);
        const float height = pose.position.y + waves.height(position.x, position.z);
        if (best && best->height >= height) return;
        best = {e, height, waves.normal(position.x, position.z), {water.flow.x, 0, water.flow.y}};
    });
    return best;
}

}  // namespace maze

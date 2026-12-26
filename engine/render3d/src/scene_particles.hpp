#pragma once
// Particles of all ParticleEmitter3D. A particle remembers how it was born; where it is follows from its age by a
// formula, so nothing adds up and drawing between two steps is exact.
#include <vector>

#include "maze/core/jobs.hpp"
#include "maze/ecs/hierarchy.hpp"
#include "maze/ecs/registry.hpp"
#include "maze/render3d/components.hpp"

namespace maze::scene {

struct ParticleData {  // as in particles.slang
    Vec3 position;
    float size = 0;
    Vec4 color;  // linear, not multiplied with alpha
    Vec3 stretch;  // half of what is added to its length, in the world
    float angle = 0;  // radians
};
static_assert(sizeof(ParticleData) == 48);

struct ParticleBatch {  // one emitter
    AssetId texture;
    ParticleBlend blend = ParticleBlend::Alpha;
    bool lit = false;
    float softness = 0, intensity = 1;
    float distance = 0;  // along the view
    std::uint32_t first = 0, count = 0;
};

class Particles {
public:
    void step(const Registry& registry, float dt);
    void clear() {
        pools_.clear();
        time_ = last_time_ = 0;
    }

    struct Drawing {
        std::vector<ParticleData> data;
        std::vector<ParticleBatch> batches;  // from back to front; so are the particles in each one with Alpha
        int left_out = 0;  // particles beyond `limit`, those of the emitters that are furthest away
    };
    // Between the last two steps.
    const Drawing& collect(const Registry& registry, const WorldPoses& poses, const View3D& view, Vec3 forward,
                           float alpha, int limit, JobSystem& jobs);

private:
    struct Particle {
        Vec3 position, velocity;  // at birth; in the space of the emitter if it is local
        double birth = 0;
        float lifetime = 1;
        std::uint32_t random = 0;
    };
    struct Pool {
        Entity entity;
        std::vector<Particle> particles;  // the oldest first
        double waiting = 0;  // part of the next particle
        std::uint64_t born = 0;
        int trigger = 0;
        bool local = false;
        std::uint64_t seen = 0;
    };
    std::vector<Pool> pools_;  // by entity index
    double time_ = 0;
    double last_time_ = 0;
    std::uint64_t steps_ = 0;
    Drawing drawing_;
};

}  // namespace maze::scene

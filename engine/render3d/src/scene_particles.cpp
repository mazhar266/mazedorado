#include "scene_particles.hpp"

#include <algorithm>
#include <cmath>
#include <functional>

#include "scene_shared.hpp"

namespace maze::scene {
namespace {

constexpr int kMostPerEmitter = 20000;

// Good enough numbers from a counter, the same on every computer.
std::uint32_t scramble(std::uint32_t v) {
    v ^= v >> 16;
    v *= 0x7FEB352Du;
    v ^= v >> 15;
    v *= 0x846CA68Bu;
    return v ^ (v >> 16);
}
struct Random {
    std::uint32_t state;
    float next() {  // 0 to 1, without 1
        state += 0x9E3779B9u;
        return static_cast<float>(scramble(state) >> 8) / 16777216.0f;
    }
};

struct Motion {
    Vec3 moved;
    Vec3 velocity;
};
// Gravity and drag towards the wind for `t` seconds.
Motion motion(Vec3 velocity, const ParticleEmitter3D& e, float t) {
    const Vec3 pull{0, -e.gravity, 0};
    if (e.drag < 1e-3f) return {velocity * t + pull * (0.5f * t * t), velocity + pull * t};
    // The speed goes towards `final`; the difference shrinks.
    const Vec3 final = e.wind + pull / e.drag;
    const float left = std::exp(-e.drag * t);
    return {final * t + (velocity - final) * ((1.0f - left) / e.drag), final + (velocity - final) * left};
}

float different(float value, float part, float random) {
    return value * (1.0f - std::clamp(part, 0.0f, 1.0f) * random);
}

}  // namespace

void Particles::step(const Registry& registry, float dt) {
    if (!(dt > 0.0f)) return;
    ++steps_;
    last_time_ = time_;
    time_ += dt;
    registry.view<ParticleEmitter3D>().each([&](Entity entity, const ParticleEmitter3D& e) {
        if (pools_.size() <= entity.index) pools_.resize(entity.index + 1);
        Pool& pool = pools_[entity.index];
        const bool fresh = pool.entity != entity || pool.seen + 1 != steps_;
        if (fresh) pool = {.entity = entity, .particles = {}, .trigger = e.trigger};
        pool.seen = steps_;
        if (pool.local != e.local_space) {  // their numbers would mean another place
            pool.particles.clear();
            pool.local = e.local_space;
        }
        std::erase_if(pool.particles, [&](const Particle& p) { return time_ - p.birth >= p.lifetime; });

        const auto most = static_cast<std::size_t>(std::clamp(e.max_particles, 1, kMostPerEmitter));
        const Pose now = world_pose(registry, entity);
        const Pose before = fresh ? now : interpolated_pose(registry, entity, 0.0f);
        const auto emit = [&](float part) {  // of this step
            const std::uint64_t number = pool.born++;
            if (pool.particles.size() >= most) return;
            const std::uint32_t seed = e.seed != 0 ? static_cast<std::uint32_t>(e.seed) : entity.index + 0x51ED27u;
            Particle p;
            p.random = scramble(scramble(seed) ^ static_cast<std::uint32_t>(number));
            Random random{p.random};
            const Vec3 place{(random.next() - 0.5f) * e.box.x, (random.next() - 0.5f) * e.box.y,
                             (random.next() - 0.5f) * e.box.z};
            // Even over the part of a sphere around the direction.
            const float cosine =
                1.0f - random.next() * (1.0f - std::cos(to_radians(std::clamp(e.spread, 0.0f, 180.0f))));
            const float sine = std::sqrt(std::max(0.0f, 1.0f - cosine * cosine)), angle = random.next() * 2.0f * kPi;
            const Quat turn = Quat::look_rotation(normalize(e.direction, {0, 1, 0}));
            const Vec3 direction = rotate(turn, {std::cos(angle) * sine, std::sin(angle) * sine, -cosine});
            p.velocity = direction * different(e.speed, e.speed_random, random.next());
            p.lifetime = std::max(different(e.lifetime, e.lifetime_random, random.next()), 0.01f);
            p.birth = last_time_ + static_cast<double>(dt) * part;
            p.position = place;
            if (!pool.local) {
                const Pose pose = lerp(before, now, part);
                p.position = pose.position + rotate(pose.rotation, place * pose.scale);
                p.velocity = rotate(pose.rotation, p.velocity);
            }
            pool.particles.push_back(p);
        };
        if (!e.active) {
            pool.waiting = 0;
            pool.trigger = e.trigger;
            return;
        }
        if (fresh || pool.trigger != e.trigger) {
            pool.trigger = e.trigger;
            for (int i = std::clamp(e.burst, 0, kMostPerEmitter); i > 0; --i)
                emit(fresh ? 0.0f : 1.0f);
        }
        const double wanted = static_cast<double>(std::clamp(e.rate, 0.0f, 20000.0f)) * dt;
        const double first = 1.0 - pool.waiting;
        pool.waiting += wanted;
        for (int i = 0; pool.waiting >= 1.0 && i < kMostPerEmitter; ++i) {
            pool.waiting -= 1.0;
            emit(static_cast<float>(std::clamp((first + i) / wanted, 0.0, 1.0)));
        }
        pool.waiting = std::min(pool.waiting, 1.0);
    });
    for (Pool& pool : pools_) {
        if (pool.seen != steps_ && pool.entity) pool = {};  // the emitter is gone, and so is what it made
    }
}

const Particles::Drawing& Particles::collect(const Registry& registry, const View3D& view, Vec3 forward, float alpha,
                                             int limit, JobSystem& jobs) {
    drawing_.batches.clear();
    drawing_.data.clear();
    drawing_.left_out = 0;
    struct Source {
        const Pool* pool;
        const ParticleEmitter3D* emitter;
        Pose pose;
        ParticleBatch batch;
    };
    std::vector<Source> sources;
    for (const Pool& pool : pools_) {
        const ParticleEmitter3D* e = pool.seen == steps_ ? registry.try_get<ParticleEmitter3D>(pool.entity) : nullptr;
        if (!e || pool.particles.empty() || pool.local != e->local_space) continue;
        Source s{&pool, e, interpolated_pose(registry, pool.entity, alpha), {}};
        s.batch.texture = e->texture;
        s.batch.blend = e->blend;
        s.batch.lit = e->lit;
        s.batch.softness = std::max(e->softness, 0.0f);
        s.batch.intensity = std::max(e->intensity, 0.0f);
        s.batch.distance = dot(s.pose.position - view.position, forward);
        sources.push_back(s);
    }
    // The closest ones get what there is.
    std::ranges::stable_sort(sources, {}, [](const Source& s) { return s.batch.distance; });
    std::uint32_t total = 0;
    for (Source& s : sources) {
        const auto count = static_cast<std::uint32_t>(s.pool->particles.size());
        s.batch.first = total;
        s.batch.count = std::min(count, static_cast<std::uint32_t>(std::max(limit, 0)) - total);
        drawing_.left_out += static_cast<int>(count - s.batch.count);
        total += s.batch.count;
    }
    drawing_.data.resize(total);

    const double time = last_time_ + (time_ - last_time_) * static_cast<double>(alpha);
    jobs.parallel_for(sources.size(), 1, [&](std::size_t begin, std::size_t end) {
        std::vector<std::pair<float, ParticleData>> sorted;
        for (std::size_t n = begin; n < end; ++n) {
            Source& s = sources[n];
            const ParticleEmitter3D& e = *s.emitter;
            const Pose& pose = s.pose;
            const Vec3 start = linear(e.color_start), stop = linear(e.color_end);
            const auto opacity = [](Color c) { return static_cast<float>(c.a) / 255.0f; };
            sorted.clear();
            // The newest ones, if there is not room for all.
            for (std::size_t i = s.pool->particles.size() - s.batch.count; i < s.pool->particles.size(); ++i) {
                const Particle& p = s.pool->particles[i];
                const auto age = static_cast<float>(time - p.birth);
                if (age < 0.0f || age >= p.lifetime) continue;
                const float t = age / p.lifetime;
                Random random{p.random ^ 0xA5A5A5A5u};
                Vec3 origin = p.position, velocity = p.velocity;
                if (s.pool->local) {
                    origin = pose.position + rotate(pose.rotation, origin * pose.scale);
                    velocity = rotate(pose.rotation, velocity);
                }
                const Motion m = motion(velocity, e, age);
                ParticleData d;
                d.position = origin + m.moved;
                d.size =
                    std::max(lerp(e.size_start, e.size_end, t), 0.0f) * different(1.0f, e.size_random, random.next());
                const Vec3 color = lerp(start, stop, t);
                const float in = e.fade_in > 0.0f ? std::min(t / e.fade_in, 1.0f) : 1.0f;
                d.color = {color.x, color.y, color.z, lerp(opacity(e.color_start), opacity(e.color_end), t) * in};
                d.stretch = m.velocity * (0.5f * e.stretch);
                const float turn = random.next(), spin = random.next() * 2.0f - 1.0f;
                d.angle = e.stretch > 0.0f || (e.spin == 0.0f && e.texture.empty())
                              ? 0.0f
                              : turn * 2.0f * kPi + to_radians(e.spin) * spin * age;
                sorted.emplace_back(dot(d.position - view.position, forward), d);
            }
            if (e.blend == ParticleBlend::Alpha)
                std::ranges::stable_sort(sorted, std::greater{}, &std::pair<float, ParticleData>::first);
            s.batch.count = static_cast<std::uint32_t>(sorted.size());
            for (std::size_t i = 0; i < sorted.size(); ++i)
                drawing_.data[s.batch.first + i] = sorted[i].second;
        }
    });
    for (auto s = sources.rbegin(); s != sources.rend(); ++s) {
        if (s->batch.count > 0) drawing_.batches.push_back(s->batch);
    }
    return drawing_;
}

}  // namespace maze::scene

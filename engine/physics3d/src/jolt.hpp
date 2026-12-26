#pragma once
// Jolt's headers, conversions, and what it needs from the engine. Private to the module.
#include <Jolt/Jolt.h>
// The one above must come first.
#include <Jolt/Core/JobSystemWithBarrier.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>

#include <atomic>
#include <cmath>
#include <condition_variable>
#include <mutex>

#include "maze/core/math3d.hpp"
#include "maze/ecs/components.hpp"

namespace maze {

class JobSystem;

inline JPH::Vec3 to_jolt(Vec3 v) { return {v.x, v.y, v.z}; }
inline JPH::Quat to_jolt(Quat q) { return {q.x, q.y, q.z, q.w}; }
inline Vec3 from_jolt(JPH::Vec3Arg v) { return {v.GetX(), v.GetY(), v.GetZ()}; }
inline Quat from_jolt(JPH::QuatArg q) { return {q.GetX(), q.GetY(), q.GetZ(), q.GetW()}; }

inline bool finite(Vec3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
inline float limit(float v, float most) { return std::clamp(v, -most, most); }
inline Vec3 limit(Vec3 v, float most) { return {limit(v.x, most), limit(v.y, most), limit(v.z, most)}; }
// v, limited, or `otherwise` when it is not a number.
inline float sane(float v, float low, float high, float otherwise) {
    return std::isfinite(v) ? std::clamp(v, low, high) : otherwise;
}
inline Vec3 sane(Vec3 v, float most, Vec3 otherwise = {}) { return finite(v) ? limit(v, most) : otherwise; }
// The same direction, but at most this long; 0 when it is not a number. What Jolt limited itself stays as it is.
inline Vec3 shorter(Vec3 v, float most, float tolerance = 1.002f) {
    v = sane(v, most * 10.0f);
    const float n = length(v);
    return n > most * tolerance ? v * (most / n) : v;
}

// The same as to_pose and to_transform in ecs/hierarchy.hpp, but with Jolt's functions for angles: those of the
// standard library differ between systems in the last digit, and then a recorded game would not be the same there.
Pose exact_pose(const Transform& t);
Transform exact_transform(const Pose& pose);

// Prepares Jolt, once for the whole program. Any thread.
void start_jolt();

// Runs Jolt's jobs on the engine's job system. The waiting thread works on them too, so a step also ends when all
// workers are busy with something else.
class JoltJobs final : public JPH::JobSystemWithBarrier {
public:
    explicit JoltJobs(maze::JobSystem& jobs);
    ~JoltJobs() override;  // waits for jobs that are still queued

    int GetMaxConcurrency() const override;
    JobHandle CreateJob(const char* name, JPH::ColorArg color, const JobFunction& function,
                        JPH::uint32 dependencies) override;
    void CreateJobs(const char* name, JPH::ColorArg color, const JobFunction& function, JobHandle* out,
                    JPH::uint32 count, JPH::uint32 dependencies) override;

private:
    void QueueJob(Job* job) override;
    void QueueJobs(Job** jobs, JPH::uint count) override;
    void FreeJob(Job* job) override;

    maze::JobSystem& jobs_;  // JobSystem alone is Jolt's here
    std::mutex mutex_;
    std::condition_variable idle_;
    int queued_ = 0;  // given to the engine and not finished; guarded by mutex_
};

}  // namespace maze

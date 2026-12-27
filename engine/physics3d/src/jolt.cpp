#include "jolt.hpp"

#include <Jolt/Core/Factory.h>
#include <Jolt/Math/Trigonometry.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/RegisterTypes.h>

#include <cstdarg>
#include <cstdio>

#include "maze/core/jobs.hpp"
#include "maze/core/log.hpp"

namespace maze {
namespace {

void trace(const char* format, ...) {
    char text[1024];
    va_list list;
    va_start(list, format);
    std::vsnprintf(text, sizeof(text), format, list);
    va_end(list);
    log::debug("jolt: {}", text);
}

#ifdef JPH_ENABLE_ASSERTS
bool assert_failed(const char* expression, const char* message, const char* file, JPH::uint line) {
    log::error("jolt: {}:{}: {} {}", file, line, expression, message ? message : "");
    return true;  // stop here
}
#endif

Quat turn_about(int axis, float degrees) {
    const float half = to_radians(std::remainder(degrees, 360.0f)) * 0.5f;
    const float s = JPH::Sin(half), c = JPH::Cos(half);
    return {axis == 0 ? s : 0.0f, axis == 1 ? s : 0.0f, axis == 2 ? s : 0.0f, c};
}

}  // namespace

void start_jolt() {
    [[maybe_unused]] static const bool started = [] {
        JPH::RegisterDefaultAllocator();
        JPH::Trace = trace;
        JPH_IF_ENABLE_ASSERTS(JPH::AssertFailed = assert_failed;)
        JPH::Factory::sInstance = new JPH::Factory();  // for the life of the program
        JPH::RegisterTypes();
        return true;
    }();
}

Pose exact_pose(const Transform& t) {
    Quat q;
    if (t.rotation != Vec3{}) {
        q = turn_about(1, t.rotation.y) * turn_about(0, t.rotation.x) * turn_about(2, t.rotation.z);
        const float n = std::sqrt(dot(q, q));
        q = {q.x / n, q.y / n, q.z / n, q.w / n};
    }
    return {t.position, q, t.scale};
}

Transform exact_transform(const Pose& pose) {
    const Quat q = pose.rotation;
    // Elements of the rotation matrix, row and column. The method is that of Quat::to_euler.
    const float r00 = 1 - 2 * (q.y * q.y + q.z * q.z), r01 = 2 * (q.x * q.y - q.z * q.w);
    const float r02 = 2 * (q.x * q.z + q.y * q.w), r10 = 2 * (q.x * q.y + q.z * q.w);
    const float r11 = 1 - 2 * (q.x * q.x + q.z * q.z), r12 = 2 * (q.y * q.z - q.x * q.w);
    const float r20 = 2 * (q.x * q.z - q.y * q.w), r21 = 2 * (q.y * q.z + q.x * q.w);
    const float r22 = 1 - 2 * (q.x * q.x + q.y * q.y);
    const float cos_x = std::sqrt(r10 * r10 + r11 * r11);
    Vec3 angles{JPH::ATan2(-r12, cos_x), 0.0f, 0.0f};
    if (cos_x > 1e-4f) {
        angles.y = JPH::ATan2(r02, r22);
        const float c = JPH::Cos(angles.y), s = JPH::Sin(angles.y);
        angles.z = JPH::ATan2(s * r21 - c * r01, c * r00 - s * r20);
    } else {
        angles.y = JPH::ATan2(-r20, r00);
    }
    const Vec3 degrees{to_degrees(angles.x) + 0.0f, to_degrees(angles.y) + 0.0f, to_degrees(angles.z) + 0.0f};
    return {pose.position, degrees, pose.scale};
}

// --- Jobs --------------------------------------------------------------------

JoltJobs::JoltJobs(maze::JobSystem& jobs) : JobSystemWithBarrier(JPH::cMaxPhysicsBarriers), jobs_(jobs) {}

JoltJobs::~JoltJobs() {
    std::unique_lock lock(mutex_);
    idle_.wait(lock, [this] { return queued_ == 0; });
}

int JoltJobs::GetMaxConcurrency() const { return static_cast<int>(jobs_.thread_count()) + 1; }

JPH::JobHandle JoltJobs::CreateJob(const char* name, JPH::ColorArg color, const JobFunction& function,
                                   JPH::uint32 dependencies) {
    Job* job = new Job(name, color, this, function, dependencies);
    JobHandle handle(job);  // before it is queued, because it could finish and be freed
    if (dependencies == 0) QueueJob(job);
    return handle;
}

void JoltJobs::CreateJobs(const char* name, JPH::ColorArg color, const JobFunction& function, JobHandle* out,
                          JPH::uint32 count, JPH::uint32 dependencies) {
    for (JPH::uint32 i = 0; i < count; ++i)
        out[i] = CreateJob(name, color, function, dependencies);
}

void JoltJobs::QueueJob(Job* job) {
    {
        const std::lock_guard lock(mutex_);
        // When the workers do not keep up, for example because they load files, the waiting thread does the job.
        if (queued_ >= 4 * GetMaxConcurrency()) return;
        ++queued_;
    }
    job->AddRef();
    jobs_.submit([this, job] {
        job->Execute();  // does nothing if another thread has done it
        job->Release();
        const std::lock_guard lock(mutex_);
        if (--queued_ == 0) idle_.notify_all();
    });
}

void JoltJobs::QueueJobs(Job** jobs, JPH::uint count) {
    for (JPH::uint i = 0; i < count; ++i)
        QueueJob(jobs[i]);
}

void JoltJobs::FreeJob(Job* job) { delete job; }

}  // namespace maze

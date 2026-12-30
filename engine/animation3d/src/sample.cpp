#include <algorithm>

#include "maze/animation3d/animation_system.hpp"
#include "rig.hpp"

namespace maze {
namespace {

Quat to_quat(Vec4 v) { return {v.x, v.y, v.z, v.w}; }

void write(Pose& pose, ChannelPath path, Vec4 value) {
    switch (path) {
    case ChannelPath::Position: pose.position = value.xyz(); break;
    case ChannelPath::Rotation: pose.rotation = normalize(to_quat(value)); break;
    case ChannelPath::Scale: pose.scale = value.xyz(); break;
    }
}

}  // namespace

void motion::sample_channel(const AnimationChannel& c, float time, Pose& pose) {
    const bool cubic = c.interpolation == Interpolation::Cubic;
    const std::size_t stride = cubic ? 3 : 1, middle = cubic ? 1 : 0;
    const std::size_t keys = std::min(c.times.size(), c.values.size() / stride);
    if (keys == 0) return;
    const auto end = c.times.begin() + static_cast<std::ptrdiff_t>(keys);
    const auto next = static_cast<std::size_t>(std::upper_bound(c.times.begin(), end, time) - c.times.begin());
    const std::size_t key = next == 0 ? 0 : next - 1;
    const Vec4 a = c.values[key * stride + middle];
    if (next == 0 || next == keys || c.interpolation == Interpolation::Step) return write(pose, c.path, a);

    const Vec4 b = c.values[next * stride + middle];
    const float seconds = c.times[next] - c.times[key];  // more than 0, because `time` lies between them
    const float t = (time - c.times[key]) / seconds;
    if (!cubic) {
        if (c.path == ChannelPath::Rotation)
            pose.rotation = slerp(to_quat(a), to_quat(b), t);
        else
            write(pose, c.path, a + (b - a) * t);
        return;
    }
    const Vec4 leave = c.values[key * 3 + 2] * seconds, arrive = c.values[next * 3] * seconds;
    const float t2 = t * t, t3 = t2 * t;
    write(pose, c.path,
          a * (2 * t3 - 3 * t2 + 1) + leave * (t3 - 2 * t2 + t) + b * (3 * t2 - 2 * t3) + arrive * (t3 - t2));
}

void sample_animation(const ModelAnimation& animation, float time, std::span<Pose> pose) {
    for (const AnimationChannel& channel : animation.channels) {
        const auto node = static_cast<std::size_t>(channel.node);
        if (node < pose.size()) motion::sample_channel(channel, time, pose[node]);
    }
}

}  // namespace maze

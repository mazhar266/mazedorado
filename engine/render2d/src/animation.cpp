#include "maze/render2d/animation.hpp"

#include <algorithm>
#include <cmath>

#include "maze/assets/asset_manager.hpp"
#include "maze/core/log.hpp"
#include "maze/ecs/registry.hpp"
#include "maze/render2d/components.hpp"

namespace maze {

namespace {

Result<void> only_keys(const Json& object, std::initializer_list<std::string_view> allowed, const std::string& where) {
    if (!object.is_object()) return Error{where + " must be an object"};
    for (const auto& [key, value] : object.items()) {
        if (std::find(allowed.begin(), allowed.end(), key) == allowed.end()) {
            return Error{"unknown key '" + key + "' in " + where};
        }
    }
    return {};
}

Result<AnimationSet> read_set(const Json& j) {
    if (auto r = only_keys(j, {"version", "frame_size", "columns", "clips"}, "the animation file"); !r) {
        return Error{r.error()};
    }
    if (!j.contains("version") || j.at("version") != 1) return Error{"the animation file needs \"version\": 1"};
    AnimationSet set;
    if (!j.contains("frame_size")) return Error{"\"frame_size\" is missing"};
    j.at("frame_size").get_to(set.frame_size);
    if (!(set.frame_size.x > 0.0f && set.frame_size.y > 0.0f)) return Error{"\"frame_size\" must be positive"};
    if (j.contains("columns")) {
        if (!j.at("columns").is_number_integer()) return Error{"\"columns\" must be a whole number"};
        set.columns = j.at("columns").get<int>();
    }
    if (set.columns < 1) return Error{"\"columns\" must be at least 1"};
    if (!j.contains("clips") || !j.at("clips").is_object()) return Error{"\"clips\" must be an object"};
    for (const auto& [name, value] : j.at("clips").items()) {
        const std::string where = "clip '" + name + "'";
        if (auto r = only_keys(value, {"frames", "fps", "loop"}, where); !r) return Error{r.error()};
        AnimationClip clip;
        if (!value.contains("frames") || !value.at("frames").is_array() || value.at("frames").empty()) {
            return Error{where + ": \"frames\" must be a list with at least one frame"};
        }
        for (const Json& frame : value.at("frames")) {
            if (!frame.is_number_integer() || frame.get<long long>() < 0 || frame.get<long long>() > 1'000'000) {
                return Error{where + ": a frame must be a whole number from 0"};
            }
            clip.frames.push_back(frame.get<int>());
        }
        if (value.contains("fps")) clip.fps = value.at("fps").get<float>();
        if (!(clip.fps > 0.0f)) return Error{where + ": \"fps\" must be more than 0"};
        if (value.contains("loop")) clip.loop = value.at("loop").get<bool>();
        set.clips.emplace(name, std::move(clip));
    }
    return set;
}

}  // namespace

Result<AnimationSet> AnimationSet::from_json(const Json& j) {
    try {
        return read_set(j);
    } catch (const std::exception& e) { return Error{std::string("wrong animation file: ") + e.what()}; }
}

Rect AnimationSet::frame_region(int frame) const {
    return {static_cast<float>(frame % columns) * frame_size.x, static_cast<float>(frame / columns) * frame_size.y,
            frame_size.x, frame_size.y};
}

std::vector<AnimationFinished> update_animations(Registry& registry, AssetManager& assets, float dt) {
    std::vector<AnimationFinished> finished;
    registry.view<SpriteAnimation, Sprite>().each([&](Entity e, SpriteAnimation& a, Sprite& sprite) {
        if (a.clip.empty()) {
            a.current.clear();                    // the same clip can then be started again
            a.time = 0.0f;
            return;
        }
        if (a.animation.empty()) return;
        const AssetHandle<AnimationSet> set = assets.load<AnimationSet>(a.animation);
        if (!set) return;
        const auto it = set->clips.find(a.clip);
        const bool started = a.current != a.clip;
        if (started) {
            a.current = a.clip;
            a.time = 0.0f;
            if (it == set->clips.end()) log::warn("animation '{}' has no clip '{}'", a.animation.str(), a.clip);
        }
        if (it == set->clips.end()) return;
        const AnimationClip& clip = it->second;
        const float duration = static_cast<float>(clip.frames.size()) / clip.fps;
        if (!started && a.playing && a.speed > 0.0f) {
            const float before = a.time;
            a.time += dt * a.speed;
            if (clip.loop) {
                if (a.time >= duration) a.time = std::fmod(a.time, duration);
            } else if (a.time >= duration) {
                a.time = duration;
                if (before < duration) finished.push_back({e, a.clip});
            }
        }
        // The small addition keeps sums of steps such as 6 / 60 from showing a frame one step late.
        const auto index = static_cast<std::size_t>(std::max(0.0f, a.time * clip.fps + 0.001f));
        const Rect region = set->frame_region(clip.frames[std::min(index, clip.frames.size() - 1)]);
        if (!(sprite.region == region)) sprite.region = region;
    });
    std::sort(finished.begin(), finished.end(),
              [](const AnimationFinished& a, const AnimationFinished& b) { return a.entity.index < b.entity.index; });
    return finished;
}

}  // namespace maze

#pragma once
#include <map>
#include <string>
#include <vector>

#include "maze/core/json.hpp"
#include "maze/ecs/entity.hpp"

namespace maze {

class AssetManager;
class Registry;

// Manifest type "animation": clips over a sprite sheet with equal frames. Frame 0 is top left, counted by row.
struct AnimationClip {
    std::vector<int> frames;
    float fps = 10.0f;
    bool loop = true;
};

struct AnimationSet {
    Vec2 frame_size;
    int columns = 1;
    std::map<std::string, AnimationClip> clips;

    static Result<AnimationSet> from_json(const Json& j);
    Rect frame_region(int frame) const;
};

// A clip that does not loop reached its last frame.
struct AnimationFinished {
    Entity entity;
    std::string clip;
};

// Advances SpriteAnimation components and writes Sprite::region. Returns the clips that ended.
std::vector<AnimationFinished> update_animations(Registry& registry, AssetManager& assets, float dt);

}  // namespace maze

#pragma once
// What the editor has to know about the components and models of 3D scenes. The folder `three` is the only part of the
// editor that uses the 3D modules; without them (MAZE_ENABLE_3D=OFF), without_3d.cpp takes its place.
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "maze/core/asset_id.hpp"
#include "maze/core/json.hpp"
#include "maze/core/math3d.hpp"
#include "maze/ecs/entity.hpp"
#include "model/view_3d.hpp"

namespace maze {
class AssetManager;
class Registry;
}  // namespace maze

namespace maze::editor {

bool built_with_3d();

enum class Icon3D {
    None,
    Entity,
    Camera,
    Sun,
    PointLight,
    SpotLight,
    Environment,
    Sound,
    Trigger,
    Collider,
    Character,
    Model
};

struct SceneHit {
    Entity entity;
    Vec3 point;
    Vec3 normal;  // of the triangle, towards the ray
    float distance = 0.0f;
};

struct ModelInfo {
    std::size_t nodes = 0;
    std::size_t triangles = 0;
    std::size_t vertices = 0;
    Aabb bounds;
    std::vector<std::string> materials;
    struct Animation {
        std::string name;
        float seconds = 0.0f;
    };
    std::vector<Animation> animations;
};

// Questions about the entities as they are in edit mode: models in their rest pose. All places are in the world.
class SceneQueries3D {
public:
    static std::unique_ptr<SceneQueries3D> create(AssetManager& assets);
    virtual ~SceneQueries3D() = default;

    // What the entity draws, relative to it; empty when that is nothing, or while its model is loading.
    virtual Aabb mesh_bounds(const Registry& registry, Entity e) = 0;
    // Around everything that is drawn or collides, or an empty box.
    virtual Aabb world_bounds(const Registry& registry, Entity e) = 0;
    virtual std::optional<SceneHit> pick(const Registry& registry,
                                         const Ray& ray) = 0;  // the first triangle that is hit

    // For entities without a visible mesh.
    virtual Icon3D icon(const Registry& registry, Entity e) = 0;
    // The form of the collider or character. Returns false without one.
    virtual bool collider_lines(const Registry& registry, Entity e, const LineFunction& line) = 0;
    virtual bool is_sensor(const Registry& registry, Entity e) = 0;
    // Where a light shines, or what a camera sees. `aspect`: width / height of the game's screen.
    virtual void helper_lines(const Registry& registry, Entity e, float aspect, const LineFunction& line) = 0;
    virtual std::optional<View3D> camera_view(const Registry& registry, Entity e, Vec2 viewport) = 0;
    virtual Entity active_camera(const Registry& registry) = 0;

    // How far the origin must be above a surface, so that something made from these components stands on it.
    virtual float height_above_ground(const Json& components) = 0;
    // Names that a text field expects, such as those of the animations. Empty when there are none.
    virtual std::vector<std::string> choices(const Registry& registry, Entity e, std::string_view component,
                                             std::string_view field) = 0;
    // Names of the materials of the entity's model, or one empty name for a simple shape.
    virtual std::vector<std::string> material_slots(const Registry& registry, Entity e) = 0;
    virtual std::optional<ModelInfo> model_info(AssetId model) = 0;  // nothing while it is loading
};

}  // namespace maze::editor

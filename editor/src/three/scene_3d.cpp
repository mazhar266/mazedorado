#include "three/scene_3d.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <tuple>
#include <utility>

#include "maze/assets/asset_manager.hpp"
#include "maze/audio/audio.hpp"
#include "maze/ecs/hierarchy.hpp"
#include "maze/ecs/registry.hpp"
#include "maze/model/model.hpp"
#include "maze/physics3d/components.hpp"
#include "maze/render3d/components.hpp"

namespace maze::editor {

namespace {

// Triangles in the rest pose, relative to the entity.
struct Triangles {
    std::shared_ptr<const ModelData> model;  // that they were made from
    std::vector<Vec3> points;
    std::vector<std::uint32_t> indices;
    Aabb bounds;
};

// `simple`: the coarsest level of detail, for outlines.
void add_part(Triangles& out, const MeshPart& part, const Mat4& matrix, const std::vector<Mat4>& joints, bool simple) {
    if (part.lods.empty()) return;
    const auto first = static_cast<std::uint32_t>(out.points.size());
    for (std::size_t v = 0; v < part.vertices.size(); ++v) {
        const Vec3 p = part.vertices[v].position;
        Vec3 place;
        if (joints.empty() || v >= part.skin.size()) {
            place = transform_point(matrix, p);
        } else {
            for (std::size_t k = 0; k < 4; ++k)
                if (const std::size_t joint = part.skin[v].joints[k]; joint < joints.size())
                    place += transform_point(joints[joint], p) * part.skin[v].weights[k];
        }
        out.points.push_back(place);
        out.bounds.include(place);
    }
    const MeshLod& lod = simple ? part.lods.back() : part.lods.front();
    for (std::size_t i = lod.first_index; i < std::size_t{lod.first_index} + lod.index_count; ++i)
        out.indices.push_back(first + part.indices[i]);
}

Triangles triangles_of(const std::shared_ptr<const ModelData>& model, const std::string& node, bool simple) {
    Triangles result;
    result.model = model;
    const int top = node.empty() ? -1 : model->find_node(node);
    if (!node.empty() && top < 0) return result;
    std::vector<Pose> rest;
    for (const ModelNode& n : model->nodes)
        rest.push_back(n.local);
    const std::vector<Mat4> matrices = node_matrices(*model, rest);
    std::vector<bool> wanted(model->nodes.size(), top < 0);
    for (std::size_t i = 0; i < model->nodes.size(); ++i) {
        const ModelNode& n = model->nodes[i];
        if (static_cast<int>(i) == top || (n.parent >= 0 && wanted[static_cast<std::size_t>(n.parent)]))
            wanted[i] = true;
        if (!wanted[i] || n.mesh < 0) continue;
        std::vector<Mat4> joints;  // a mesh with a skin follows its joints, not its node
        if (n.skin >= 0) {
            const Skin& skin = model->skins[static_cast<std::size_t>(n.skin)];
            for (std::size_t k = 0; k < skin.joints.size(); ++k)
                joints.push_back(matrices[static_cast<std::size_t>(skin.joints[k])] * skin.inverse_bind[k]);
        }
        for (const MeshPart& part : model->meshes[static_cast<std::size_t>(n.mesh)].parts)
            add_part(result, part, matrices[i], joints, simple);
    }
    return result;
}

Mat4 matrix_of(const Registry& registry, Entity e) { return world_pose(registry, e).matrix(); }

// Of what the entity draws.
Mat4 mesh_matrix(const Registry& registry, Entity e) {
    Pose pose = world_pose(registry, e);
    pose.position = transform_point(pose.matrix(), registry.get<MeshRenderer>(e).offset);
    return pose.matrix();
}

class Queries final : public SceneQueries3D {
public:
    explicit Queries(AssetManager& assets) : assets_(assets) {}

    Aabb mesh_bounds(const Registry& registry, Entity e) override {
        const Triangles* found = mesh(registry, e, false);
        if (!found || found->bounds.empty()) return {};
        const Vec3 offset = registry.get<MeshRenderer>(e).offset;
        return {found->bounds.min + offset, found->bounds.max + offset};
    }

    Aabb world_bounds(const Registry& registry, Entity e) override {
        Aabb box;
        if (const Aabb mesh_box = mesh_bounds(registry, e); !mesh_box.empty())
            box.include(transform(matrix_of(registry, e), mesh_box));
        collider_lines(registry, e, [&](Vec3 a, Vec3 b) {
            box.include(a);
            box.include(b);
        });
        return box;
    }

    std::optional<SceneHit> pick(const Registry& registry, const Ray& ray) override {
        std::optional<SceneHit> best;
        for (const Entity e : registry.view<MeshRenderer, Transform>().entities()) {
            if (!registry.get<MeshRenderer>(e).visible) continue;
            const Triangles* triangles = mesh(registry, e, false);
            if (!triangles || triangles->bounds.empty()) continue;
            const Mat4 matrix = mesh_matrix(registry, e);
            const auto box_distance = intersect(ray, transform(matrix, triangles->bounds));
            if (!box_distance || (best && *box_distance > best->distance)) continue;
            for (std::size_t i = 0; i + 2 < triangles->indices.size(); i += 3) {
                const Vec3 a = transform_point(matrix, triangles->points[triangles->indices[i]]);
                const Vec3 b = transform_point(matrix, triangles->points[triangles->indices[i + 1]]);
                const Vec3 c = transform_point(matrix, triangles->points[triangles->indices[i + 2]]);
                const std::optional<float> distance = intersect_triangle(ray, a, b, c);
                if (!distance || (best && *distance >= best->distance)) continue;
                Vec3 normal = normalize(cross(b - a, c - a), {0, 1, 0});
                if (dot(normal, ray.direction) > 0.0f) normal = -normal;
                best = SceneHit{e, ray.at(*distance), normal, *distance};
            }
        }
        return best;
    }

    Icon3D icon(const Registry& registry, Entity e) override {
        if (registry.has<Camera3D>(e)) return Icon3D::Camera;
        if (registry.has<DirectionalLight>(e)) return Icon3D::Sun;
        if (registry.has<PointLight>(e)) return Icon3D::PointLight;
        if (registry.has<SpotLight>(e)) return Icon3D::SpotLight;
        if (const MeshRenderer* mesh_renderer = registry.try_get<MeshRenderer>(e)) {
            if (mesh_renderer->visible && !mesh_bounds(registry, e).empty()) return Icon3D::None;
            return Icon3D::Model;  // no model yet, or hidden
        }
        if (registry.has<Environment>(e)) return Icon3D::Environment;
        if (registry.has<AudioSource>(e)) return Icon3D::Sound;
        if (registry.has<CharacterController3D>(e)) return Icon3D::Character;
        if (const Collider3D* collider = registry.try_get<Collider3D>(e))
            return collider->sensor ? Icon3D::Trigger : Icon3D::Collider;
        return Icon3D::Entity;
    }

    bool is_sensor(const Registry& registry, Entity e) override {
        const Collider3D* collider = registry.try_get<Collider3D>(e);
        return collider && collider->sensor;
    }

    bool collider_lines(const Registry& registry, Entity e, const LineFunction& line) override {
        const Pose pose = world_pose(registry, e);
        if (const auto* character = registry.try_get<CharacterController3D>(e)) {
            const float half = std::max(character->height * 0.5f - character->radius, 0.0f);
            capsule({pose.position + Vec3{0.0f, character->height * 0.5f, 0.0f}, {}, {1, 1, 1}}, character->radius,
                    half, line);
            return true;
        }
        const Collider3D* collider = registry.try_get<Collider3D>(e);
        if (!collider) return false;
        const auto absolute = [](Vec3 v) { return Vec3{std::abs(v.x), std::abs(v.y), std::abs(v.z)}; };
        const Vec3 scale = absolute(pose.scale);
        const Pose center{
            pose.position + rotate(pose.rotation, pose.scale * collider->offset), pose.rotation, {1, 1, 1}};
        const Vec3 size = absolute(collider->size) * scale;
        const float wide = std::max(scale.x, scale.z);
        const Vec3 x = rotate(center.rotation, {1, 0, 0}), y = rotate(center.rotation, {0, 1, 0}),
                   z = rotate(center.rotation, {0, 0, 1});
        switch (collider->shape) {
        case ColliderShape3D::Box: box_lines(center, {size * -0.5f, size * 0.5f}, line); break;
        case ColliderShape3D::Sphere: {
            const float radius = std::abs(collider->size.x) * 0.5f * std::max(wide, scale.y);
            circle_lines(center.position, x, y, radius, line);
            circle_lines(center.position, y, z, radius, line);
            circle_lines(center.position, z, x, radius, line);
            break;
        }
        case ColliderShape3D::Capsule: {
            const float radius = std::abs(collider->size.x) * 0.5f * wide;
            capsule(center, radius, std::max(size.y * 0.5f - radius, 0.0f), line);
            break;
        }
        case ColliderShape3D::Cylinder: {
            const float radius = std::abs(collider->size.x) * 0.5f * wide;
            const Vec3 up = y * (size.y * 0.5f);
            circle_lines(center.position + up, x, z, radius, line);
            circle_lines(center.position - up, x, z, radius, line);
            for (const Vec3 side : {x, z, -x, -z})
                line(center.position + side * radius + up, center.position + side * radius - up);
            break;
        }
        case ColliderShape3D::Convex:
        case ColliderShape3D::Mesh: {
            const Triangles* triangles = model_triangles(collider->model, collider->node, true);
            if (!triangles) break;
            constexpr std::size_t kMost = 6000;  // more would be a solid colour
            const Mat4 matrix = Mat4::trs(pose.position + rotate(pose.rotation, pose.scale * collider->offset),
                                          pose.rotation, pose.scale);
            if (collider->shape == ColliderShape3D::Convex || triangles->indices.size() > kMost) {
                box_lines(
                    {pose.position + rotate(pose.rotation, pose.scale * collider->offset), pose.rotation, pose.scale},
                    triangles->bounds, line);
                break;
            }
            for (std::size_t i = 0; i + 2 < triangles->indices.size(); i += 3)
                for (const std::size_t k : {0u, 1u, 2u}) {
                    const std::uint32_t a = triangles->indices[i + k], b = triangles->indices[i + (k + 1) % 3];
                    if (a < b)
                        line(transform_point(matrix, triangles->points[a]),
                             transform_point(matrix, triangles->points[b]));
                }
            break;
        }
        }
        return true;
    }

    void helper_lines(const Registry& registry, Entity e, float aspect, const LineFunction& line) override {
        const Pose pose = world_pose(registry, e);
        const Vec3 forward = rotate(pose.rotation, {0, 0, -1}), up = rotate(pose.rotation, {0, 1, 0}),
                   right = rotate(pose.rotation, {1, 0, 0});
        if (registry.has<DirectionalLight>(e)) {
            circle_lines(pose.position, right, up, 0.4f, line);
            for (int i = 0; i < 8; ++i) {
                const float angle = kPi * static_cast<float>(i) / 4.0f;
                const Vec3 from = pose.position + (right * std::cos(angle) + up * std::sin(angle)) * 0.4f;
                line(from, from + forward * 2.0f);
            }
        }
        if (const PointLight* light = registry.try_get<PointLight>(e)) {
            circle_lines(pose.position, {1, 0, 0}, {0, 1, 0}, light->range, line);
            circle_lines(pose.position, {0, 1, 0}, {0, 0, 1}, light->range, line);
            circle_lines(pose.position, {0, 0, 1}, {1, 0, 0}, light->range, line);
        }
        if (const SpotLight* light = registry.try_get<SpotLight>(e)) {
            for (const float degrees : {light->outer_angle, std::min(light->inner_angle, light->outer_angle)}) {
                const float angle = to_radians(degrees), radius = light->range * std::sin(angle);
                const Vec3 center = pose.position + forward * (light->range * std::cos(angle));
                circle_lines(center, right, up, radius, line);
                if (degrees != light->outer_angle) break;
                for (const Vec3 side : {right, up, -right, -up})
                    line(pose.position, center + side * radius);
            }
        }
        if (const Camera3D* camera = registry.try_get<Camera3D>(e)) {
            // As far as is useful to see: the far plane of a perspective camera is infinitely far away.
            const bool perspective = camera->projection == Projection::Perspective;
            const float near_plane = camera->near_plane;
            const float far_plane =
                perspective ? std::max(4.0f, near_plane * 2.0f) : std::min(camera->far_plane, 1000.0f);
            const auto corner = [&](float distance, int i) {
                const float half =
                    perspective ? distance * std::tan(to_radians(camera->fov) * 0.5f) : camera->height * 0.5f;
                const float x = i == 0 || i == 3 ? -1.0f : 1.0f, y = i < 2 ? 1.0f : -1.0f;
                return pose.position + forward * distance + right * (x * half * aspect) + up * (y * half);
            };
            for (int i = 0; i < 4; ++i) {
                line(corner(near_plane, i), corner(near_plane, (i + 1) % 4));
                line(corner(far_plane, i), corner(far_plane, (i + 1) % 4));
                line(corner(near_plane, i), corner(far_plane, i));
            }
        }
    }

    std::optional<View3D> camera_view(const Registry& registry, Entity e, Vec2 viewport) override {
        const Camera3D* camera = registry.try_get<Camera3D>(e);
        if (!camera || viewport.x <= 0.0f || viewport.y <= 0.0f) return std::nullopt;
        const Pose pose = world_pose(registry, e);
        if (camera->projection == Projection::Perspective)
            return View3D::perspective(pose, camera->fov, camera->near_plane, viewport);
        return View3D::orthographic(pose, camera->height, camera->near_plane,
                                    std::max(camera->far_plane, camera->near_plane * 1.001f), viewport);
    }

    Entity active_camera(const Registry& registry) override {
        for (const Entity e : registry.view<Camera3D, Transform>().entities())
            if (registry.get<Camera3D>(e).active) return e;
        return kNullEntity;
    }

    float height_above_ground(const Json& components) override {
        for (const char* high : {"DirectionalLight", "PointLight", "SpotLight", "Camera3D"})
            if (components.contains(high)) return 2.0f;  // on the ground they are of no use
        const Json mesh_renderer = components.value("MeshRenderer", Json::object());
        if (!mesh_renderer.is_object()) return 0.0f;
        const std::string shape = mesh_renderer.value("shape", "model");
        float scale = 1.0f;
        if (const Json place = components.value("Transform", Json::object()); place.contains("scale"))
            scale = std::abs(place["scale"].get<Vec3>().y);
        const float lifted = mesh_renderer.contains("offset") ? mesh_renderer["offset"].get<Vec3>().y : 0.0f;
        const auto lowest = [&](const Aabb& box) { return box.empty() ? 0.0f : -(box.min.y + lifted) * scale; };
        static const std::map<std::string, MeshShape> shapes = {{"box", MeshShape::Box},
                                                                {"sphere", MeshShape::Sphere},
                                                                {"plane", MeshShape::Plane},
                                                                {"cylinder", MeshShape::Cylinder},
                                                                {"capsule", MeshShape::Capsule}};
        if (const auto simple = shapes.find(shape); simple != shapes.end())
            return lowest(shape_mesh(simple->second).bounds);
        const std::string id = mesh_renderer.value("model", "");
        if (id.empty()) return components.contains("Collider3D") ? 0.5f * scale : 0.0f;
        const AssetHandle<ModelData> model = assets_.load_now<ModelData>(AssetId(id));
        if (!model || model->bounds.empty()) return 0.0f;
        // Many models have their origin on the ground, and may have roots or feet that are a little below it.
        const Aabb& box = model->bounds;
        return -box.min.y > (box.max.y - box.min.y) * 0.2f ? lowest(box) : 0.0f;
    }

    std::vector<std::string> choices(const Registry& registry, Entity e, std::string_view component,
                                     std::string_view field) override {
        const bool node = field == "node" || field == "overlay_node";
        const bool animation = component == "Animator" && (field == "animation" || field == "overlay");
        if (!node && !animation) return {};
        AssetId id;
        if (component == "Collider3D") {
            if (const auto* collider = registry.try_get<Collider3D>(e)) id = collider->model;
        } else {
            const Entity owner = component == "NodeAttachment" ? registry.parent(e) : e;
            if (const auto* mesh_renderer = registry.try_get<MeshRenderer>(owner)) id = mesh_renderer->model;
        }
        const AssetHandle<ModelData> model = id.empty() ? AssetHandle<ModelData>() : load(id);
        std::vector<std::string> names;
        if (!model) return names;
        if (node) {
            for (const ModelNode& n : model->nodes)
                if (!n.name.empty()) names.push_back(n.name);
        } else {
            for (const ModelAnimation& a : model->animations)
                names.push_back(a.name);
        }
        return names;
    }

    std::vector<std::string> material_slots(const Registry& registry, Entity e) override {
        const MeshRenderer* mesh_renderer = registry.try_get<MeshRenderer>(e);
        if (!mesh_renderer) return {};
        if (mesh_renderer->shape != MeshShape::Model) return {""};
        const AssetHandle<ModelData> model =
            mesh_renderer->model.empty() ? AssetHandle<ModelData>() : load(mesh_renderer->model);
        return model ? model->material_names : std::vector<std::string>{};
    }

    std::optional<ModelInfo> model_info(AssetId id) override {
        const AssetHandle<ModelData> model = load(id);
        if (!model) return std::nullopt;
        ModelInfo info;
        info.nodes = model->nodes.size();
        for (const Mesh& m : model->meshes)
            for (const MeshPart& part : m.parts) {
                info.vertices += part.vertices.size();
                if (!part.lods.empty()) info.triangles += part.lods.front().index_count / 3;
            }
        info.bounds = model->bounds;
        info.materials = model->material_names;
        for (const ModelAnimation& a : model->animations)
            info.animations.push_back({a.name, a.duration});
        return info;
    }

private:
    static void capsule(const Pose& center, float radius, float half, const LineFunction& line) {
        const Vec3 x = rotate(center.rotation, {1, 0, 0}), y = rotate(center.rotation, {0, 1, 0}),
                   z = rotate(center.rotation, {0, 0, 1});
        const Vec3 top = center.position + y * half, bottom = center.position - y * half;
        circle_lines(top, x, z, radius, line);
        circle_lines(bottom, x, z, radius, line);
        for (const Vec3 side : {x, z}) {
            circle_lines(top, side, y, radius, line, 180.0f);
            circle_lines(bottom, side, -y, radius, line, 180.0f);
            line(top + side * radius, bottom + side * radius);
            line(top - side * radius, bottom - side * radius);
        }
    }

    // The handle is kept, so the model is not loaded again and again when only the editor uses it.
    AssetHandle<ModelData> load(AssetId id) {
        AssetHandle<ModelData>& handle = handles_[id.index()];
        const AssetInfo* info = assets_.info(id);
        if (!info || info->type != "model") return {};
        handle = assets_.load<ModelData>(id);
        return handle;
    }

    const Triangles* model_triangles(AssetId id, const std::string& node, bool simple) {
        if (id.empty()) return nullptr;
        const AssetHandle<ModelData> model = load(id);
        if (!model) return nullptr;
        Triangles& cached = models_[{id.index(), node, simple}];
        if (const std::shared_ptr<const ModelData> data = model.share(); cached.model != data)
            cached = triangles_of(data, node, simple);
        return &cached;
    }

    const Triangles* mesh(const Registry& registry, Entity e, bool simple) {
        const MeshRenderer* mesh_renderer = registry.try_get<MeshRenderer>(e);
        if (!mesh_renderer || !registry.has<Transform>(e)) return nullptr;
        if (mesh_renderer->shape == MeshShape::Model)
            return model_triangles(mesh_renderer->model, mesh_renderer->node, simple);
        Triangles& cached = shapes_[mesh_renderer->shape];
        if (cached.points.empty())
            for (const MeshPart& part : shape_mesh(mesh_renderer->shape).parts)
                add_part(cached, part, {}, {}, false);
        return &cached;
    }

    AssetManager& assets_;
    std::map<std::uint32_t, AssetHandle<ModelData>> handles_;
    std::map<std::tuple<std::uint32_t, std::string, bool>, Triangles> models_;
    std::map<MeshShape, Triangles> shapes_;
};

}  // namespace

bool built_with_3d() { return true; }

std::unique_ptr<SceneQueries3D> SceneQueries3D::create(AssetManager& assets) {
    return std::make_unique<Queries>(assets);
}

}  // namespace maze::editor

#include "scene_extract.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <functional>
#include <utility>

#include "maze/assets/asset_manager.hpp"

namespace maze::scene {
namespace {

Vec3 column3(const Mat4& m, int c) { return m.column(c).xyz(); }

const AssetId kNoModel;

float largest_scale(const Mat4& m) {
    return std::sqrt(std::max(
        {dot(column3(m, 0), column3(m, 0)), dot(column3(m, 1), column3(m, 1)), dot(column3(m, 2), column3(m, 2))}));
}
bool mirrored(const Mat4& m) { return dot(cross(column3(m, 0), column3(m, 1)), column3(m, 2)) < 0.0f; }

float distance_to(const Aabb& box, Vec3 p) {
    const Vec3 d{std::max({box.min.x - p.x, 0.0f, p.x - box.max.x}), std::max({box.min.y - p.y, 0.0f, p.y - box.max.y}),
                 std::max({box.min.z - p.z, 0.0f, p.z - box.max.z})};
    return length(d);
}

bool below(const ModelData& model, int node, int top) {
    while (node > top)
        node = model.nodes[static_cast<std::size_t>(node)].parent;
    return node == top;
}

Mat4 perspective_square(float tangent, float near_plane) {
    return Mat4::perspective(to_degrees(2.0f * std::atan(tangent)), 1.0f, near_plane);
}

Mat4 look_along(Vec3 eye, Vec3 direction) {
    const Vec3 up = std::abs(direction.y) > 0.99f ? Vec3{0, 0, 1} : Vec3{0, 1, 0};
    return Mat4::look_at(eye, eye + direction, up);
}

// From clip space to a part of a texture: x and y from 0 to 1, y down. Works before the division by w.
Mat4 clip_to_texture(float x, float y, float size) {
    Mat4 m;
    m.at(0, 0) = 0.5f * size;
    m.at(0, 3) = 0.5f * size + x;
    m.at(1, 1) = -0.5f * size;
    m.at(1, 3) = 0.5f * size + y;
    return m;
}

}  // namespace

ExtractView make_view(const View3D& view, int width, int height) {
    ExtractView v;
    v.view = view;
    v.width = width;
    v.height = height;
    v.orthographic = view.projection.at(3, 3) != 0.0f;
    const Vec4 row = view.view.row(2);
    v.forward = normalize(Vec3{-row.x, -row.y, -row.z}, {0, 0, -1});
    // Reversed depth without a far plane: z_clip = near. Orthographic: z_clip = a * z + b is 1 at the near plane.
    v.near_plane = v.orthographic ? (view.projection.at(2, 3) - 1.0f) / std::max(view.projection.at(2, 2), 1e-12f)
                                  : view.projection.at(2, 3);
    return v;
}

namespace {
constexpr std::size_t kMoreItems = 256;  // such as decals; without room for them the list would double its size

// For a list that is filled anew in each picture. The first picture of a scene can have a hundred times as many things
// as the following ones, when the field has taken over what stands still. Nobody needs that memory again.
template <class T> void make_room(std::vector<T>& list, std::size_t size) {
    if (list.capacity() >= size && list.capacity() / 8 <= std::max<std::size_t>(size, 512)) return;
    std::vector<T>().swap(list);
    list.reserve(size);
}
}  // namespace

void Extractor::forget() {
    first_picture_ = true;
    field_.clear();
    past_.clear();
    past_worlds_.clear();
    past_lods_.clear();
    past_rows_.clear();
    weather_.forget();
}

Scene& Extractor::extract(const Registry& registry, ExtractView& view, float alpha, const RenderSettings3D& settings) {
    ++frame_;
    scene_.stats = {};
    scene_.environment = {};
    if (const Entity e = registry.view<Environment>().first()) scene_.environment = registry.get<Environment>(e);
    view.exposure = std::exp2(scene_.environment.exposure);
    alpha_ = alpha;
    use_field_ = settings.gpu_culling;
    if (std::exchange(reach_, settings.detail_distance) != settings.detail_distance) field_.clear();
    // Another pattern of noise in each picture, for temporal anti-aliasing.
    const bool temporal = settings.anti_aliasing == AntiAliasing3D::Temporal;
    scene_.weather = weather_.constants(registry, view.view.position, alpha,
                                        temporal ? 5.588238f * static_cast<float>(frame_ % 64) : -1.0f);
    scene_.weather.detail = static_cast<std::uint32_t>(settings.material_detail);
    wind_shadows_ = settings.wind_shadows;
    still_shadows_ = settings.still_shadows;
    if (length(view.view.position - still_camera_) > still_shadows_) still_camera_ = view.view.position;
    scene_.wet = scene_.weather.wetness > 0.0f || scene_.weather.puddles > 0.0f;
    collect(registry, alpha, view.view.position);
    place(registry, view, settings);
    find_lights(registry, view, settings);
    make_cover(registry, view);
    add_decals(registry, view);
    make_lists(view.view.position);
    return scene_;
}

// --- things ------------------------------------------------------------------------

// An entity with several models gets a record for each one that may be seen now. Which of them it is, is decided for
// each item: a model can stand at thousands of places.
void Extractor::choose_models(const Registry& registry, float alpha, Vec3 camera) {
    const std::size_t count = records_.size();
    for (std::size_t i = 0; i < count; ++i) {
        const MeshRenderer& mesh = *records_[i].mesh;
        if (mesh.lod_models.empty() || mesh.shape != MeshShape::Model) continue;
        const std::array ends{mesh.lod_distances.x * reach_, mesh.lod_distances.y * reach_,
                              mesh.lod_distances.z * reach_};
        std::size_t levels = 0;
        while (levels < std::min(mesh.lod_models.size(), ends.size()) &&
               ends[levels] > (levels == 0 ? 0.0f : ends[levels - 1]))
            ++levels;
        if (levels == 0) continue;
        // How far its places can be away from it. Any of the models can be missing: nothing is drawn there then.
        const Pose pose = interpolated_pose(registry, records_[i].entity, alpha);
        float reach = 0;
        for (std::size_t level = 0; level <= levels; ++level) {
            const AssetId& id = level == 0 ? mesh.model : mesh.lod_models[level - 1];
            if (id.empty()) continue;
            const AssetHandle<ModelData> handle = assets_.load<ModelData>(id);
            if (handle && !handle->bounds.empty())
                reach = std::max(reach, (length(handle->bounds.center()) + length(handle->bounds.half_size())) *
                                            largest_scale(pose.matrix()));
        }
        const float distance = length(pose.position - camera);
        const Record base = records_[i];
        bool first = true;
        for (std::size_t level = 0; level <= levels; ++level) {
            if ((level == 0 ? mesh.model : mesh.lod_models[level - 1]).empty()) continue;
            Record r = base;
            r.level_start = level == 0 ? 0.0f : ends[level - 1];
            r.level_end = level == levels ? 0.0f : ends[level];
            // The graphics card decides by itself, so it needs all of them.
            if (!use_field_ &&
                (distance + reach < r.level_start * 0.9f || (r.level_end > 0.0f && distance - reach > r.level_end)))
                continue;
            if (level > 0) r.model_id = &mesh.lod_models[level - 1];
            if (std::exchange(first, false)) {
                records_[i] = r;
            } else {
                records_.push_back(r);
            }
        }
        if (first) records_[i].model_id = &kNoModel;  // nothing of it is close enough
    }
}

// Main thread: finds the assets of every entity.
void Extractor::collect(const Registry& registry, float alpha, Vec3 camera) {
    records_.clear();
    materials_.clear();
    const bool had_field = field_.size() > 0;
    field_.begin(use_field_);
    if (had_field && field_.size() == 0) first_picture_ = true;  // do not wait again
    if (field_.size() == 0) {
        registry.view<MeshRenderer>().each([&](Entity e, const MeshRenderer& mesh) {
            if (mesh.visible) records_.push_back({.entity = e, .mesh = &mesh});
        });
    } else {
        // What stands still on the graphics card needs no more than this look.
        asked_.clear();
        registry.view<MeshRenderer>().each([&](Entity e, const MeshRenderer& mesh) {
            if (mesh.visible) asked_.emplace_back(e, &mesh);
        });
        jobs_.parallel_for(asked_.size(), 1024, [&](std::size_t begin, std::size_t end) {
            for (; begin < end; ++begin)
                if (field_.keeps(registry, alpha, asked_[begin].first, *asked_[begin].second))
                    asked_[begin].second = nullptr;
        });
        for (const auto& [entity, mesh] : asked_)
            if (mesh) records_.push_back({.entity = entity, .mesh = mesh});
        field_.end();
    }
    scene_.stats.gpu_objects = static_cast<int>(field_.size());
    choose_models(registry, alpha, camera);
    std::ranges::stable_sort(records_, {}, [](const Record& r) { return r.entity.index; });

    std::uint32_t items = 0, joints = 0;
    std::erase_if(records_, [&](Record& r) {
        const MeshRenderer& mesh = *r.mesh;
        std::shared_ptr<const ModelData> data;
        bool missing = false;
        if (mesh.shape != MeshShape::Model) {
            r.model = &resources_.shape(mesh.shape);
        } else {
            const AssetId& id = r.model_id ? *r.model_id : mesh.model;
            if (id.empty()) return true;
            const AssetHandle<ModelData> handle = assets_.load<ModelData>(id);
            data = handle.share();
            if (!data && handle.state() == AssetState::Loading) return true;
            if (data) {
                r.model = resources_.model(data);
                if (!r.model) return true;  // comes in one of the next frames
                missing = !r.model->error.empty();
            }
            if (!data || missing) {  // something to see in the place of the model
                missing = true;
                data = nullptr;
                r.model = &resources_.shape(MeshShape::Box);
            }
        }
        r.data = data.get();
        if (r.data && !mesh.node.empty()) {
            r.top_node = r.data->find_node(mesh.node);
            if (r.top_node < 0) return true;
        }
        const GpuModel& model = *r.model;
        if (r.data) r.nodes = node_matrices_ ? node_matrices_(r.entity, alpha) : std::span<const Mat4>{};
        if (r.nodes.size() != model.rest_pose.size()) r.nodes = model.rest_pose;

        // One material for each slot, and one more for parts without a slot.
        const bool fade = mesh.color.a < 255;
        const std::size_t slots = r.data ? r.data->materials.size() : 1;
        r.first_material = static_cast<std::uint32_t>(materials_.size());
        for (std::size_t i = 0; i <= slots; ++i) {
            const GpuMaterial* material = nullptr;
            if (missing) {
                material = resources_.missing_material(fade);
            } else if (i < slots && i < mesh.materials.size() && !mesh.materials[i].empty()) {
                const AssetHandle<MaterialData> handle = assets_.load<MaterialData>(mesh.materials[i]);
                if (const std::shared_ptr<const MaterialData> own = handle.share()) {
                    material = resources_.material(own, fade);
                } else if (handle.state() == AssetState::Failed) {
                    material = resources_.missing_material(fade);
                }
            } else if (r.data && i < slots) {
                material = resources_.material({data, &data->materials[i]}, fade);
            } else {
                material = resources_.default_material(fade);
            }
            materials_.push_back(material);
        }
        if (model.joint_count > 0) {
            r.first_joint = joints;
            joints += model.joint_count;
        }
        r.first_item = items;
        r.items = static_cast<std::uint32_t>(model.draws.size());
        items += r.items;
        return false;
    });
    make_room(scene_.items, items + kMoreItems);
    scene_.items.assign(items, {});
    scene_.skin_rows.assign(std::size_t{joints} * 3, {});
}

// All threads: matrices, boxes, level of detail, and what is in the picture.
void Extractor::place(const Registry& registry, const ExtractView& view, const RenderSettings3D& settings) {
    const Frustum frustum = Frustum::from_matrix(view.view.view_projection());
    const auto old_rows = static_cast<std::uint32_t>(scene_.skin_rows.size());
    std::uint32_t highest = 0;
    for (std::uint32_t n = 0; n < records_.size(); ++n) {
        highest = std::max(highest, records_[n].entity.index + 1);
        const bool same = n > 0 && records_[n - 1].entity == records_[n].entity;
        records_[n].first_of_entity = same ? records_[n - 1].first_of_entity : n;
    }
    if (past_.size() < highest) past_.resize(highest);
    // Of all models of the entity that starts with this record.
    const auto items_of = [&](std::uint32_t first) {
        std::uint32_t sum = 0;
        for (std::size_t n = first; n < records_.size() && records_[n].entity == records_[first].entity; ++n)
            sum += records_[n].items;
        return sum;
    };
    joint_matrices_.resize(old_rows / 3);
    moved_.assign(records_.size(), 0);

    jobs_.parallel_for(records_.size(), 32, [&](std::size_t begin, std::size_t end) {
        for (std::size_t n = begin; n < end; ++n) {
            Record& r = records_[n];
            const MeshRenderer& mesh = *r.mesh;
            r.pose = interpolated_pose(registry, r.entity, alpha_);
            Pose shown = r.pose;
            if (mesh.offset != Vec3{}) shown.position = transform_point(shown.matrix(), mesh.offset);
            r.world = shown.matrix();
            r.tint = linear(mesh.color);
            const Record& first = records_[r.first_of_entity];
            const Past& past = past_[r.entity.index];
            r.known = past.generation == r.entity.generation && past.frame + 1 == frame_ && past.model == first.model &&
                      past.items == items_of(r.first_of_entity);
            r.past_item = past.first_item + (r.first_item - first.first_item);
            if (r.first_joint == kNoSkin) continue;
            std::size_t place = r.first_joint;
            for (const Skin& skin : r.data->skins) {
                for (std::size_t j = 0; j < skin.joints.size(); ++j, ++place) {
                    joint_matrices_[place] = r.nodes[static_cast<std::size_t>(skin.joints[j])] * skin.inverse_bind[j];
                    for (int row = 0; row < 3; ++row)
                        scene_.skin_rows[place * 3 + static_cast<std::size_t>(row)] = joint_matrices_[place].row(row);
                }
            }
        }
    });
    jobs_.parallel_for(scene_.items.size(), 128,
                       [&](std::size_t begin, std::size_t end) { place_items(view, frustum, settings, begin, end); });
    for (std::size_t n = 0; n < records_.size(); ++n) {
        Record& r = records_[n];
        r.still = r.known && moved_[n] == 0 ? past_[r.entity.index].still + 1 : 0;
        if (still_shadows_ <= 0.0f) continue;
        constexpr int kCalm = 10;  // pictures
        for (std::uint32_t i = r.first_item; i < r.first_item + r.items; ++i)
            scene_.items[i].moves = r.still < kCalm || scene_.items[i].skin != kNoSkin;
    }

    // Remember the places for the next picture.
    scene_.skin_rows.insert(scene_.skin_rows.end(), past_rows_.begin(), past_rows_.end());
    past_rows_.assign(scene_.skin_rows.begin(), scene_.skin_rows.begin() + old_rows);
    make_room(past_worlds_, scene_.items.size());
    past_worlds_.resize(scene_.items.size());
    past_lods_.resize(scene_.items.size());
    for (std::size_t i = 0; i < scene_.items.size(); ++i) {
        past_worlds_[i] = scene_.items[i].world;
        past_lods_[i] = scene_.items[i].lod;
    }
    for (std::uint32_t n = 0; n < records_.size(); ++n) {
        const Record& r = records_[n];
        Past& past = past_[r.entity.index];
        if (r.first_of_entity != n) {
            past.still = std::min(past.still, r.still);
            continue;
        }
        past = {.generation = r.entity.generation,
                .frame = frame_,
                .model = r.model,
                .first_item = r.first_item,
                .items = items_of(n),
                .first_joint = r.first_joint,
                .still = r.still};
    }
}

void Extractor::place_items(const ExtractView& view, const Frustum& frustum, const RenderSettings3D& settings,
                            std::size_t begin, std::size_t end) {
    const float pixels = 0.5f * static_cast<float>(view.height) * std::abs(view.view.projection.at(1, 1));
    const auto old_rows = static_cast<std::uint32_t>(joint_matrices_.size() * 3);
    // Records without items lie between the others; the last one that starts here or before has this item.
    std::size_t n = static_cast<std::size_t>(
                        std::ranges::upper_bound(records_, static_cast<std::uint32_t>(begin), {}, &Record::first_item) -
                        records_.begin()) -
                    1;
    for (std::size_t i = begin; i < end; ++i) {
        while (i >= records_[n].first_item + records_[n].items)
            ++n;
        Record& r = records_[n];
        const MeshRenderer& mesh = *r.mesh;
        const GpuModel& model = *r.model;
        const GpuModel::Draw& draw = model.draws[i - r.first_item];
        Item& item = scene_.items[i];
        if (r.top_node >= 0 && !below(*r.data, draw.node, r.top_node)) continue;
        const std::size_t slots = r.data ? r.data->materials.size() : 1;
        const auto slot = static_cast<std::size_t>(draw.material);
        item.material = materials_[r.first_material + (draw.material < 0 ? slots : std::min(slot, slots))];
        if (!item.material) {  // still loading
            std::atomic_ref(r.complete).store(false, std::memory_order_relaxed);
            continue;
        }
        const std::size_t past_item = r.past_item + (i - r.first_item);
        item.model = &model;
        item.part = &model.parts[draw.part];
        if (draw.skin >= 0) {
            const std::uint32_t offset = model.skin_offset[static_cast<std::size_t>(draw.skin)];
            item.world = r.world;
            item.skin = (r.first_joint + offset) * 3;
            item.skin_rows =
                static_cast<std::uint32_t>(r.data->skins[static_cast<std::size_t>(draw.skin)].joints.size() * 3);
            const std::uint32_t first = records_[r.first_of_entity].first_joint,
                                past = past_[r.entity.index].first_joint;
            const bool known = r.known && first != kNoSkin && past != kNoSkin;
            item.previous_skin = known ? old_rows + (past + (r.first_joint - first) + offset) * 3 : item.skin;
            Aabb box;
            for (std::size_t j = 0; j < item.part->joint_bounds.size(); ++j) {
                if (!item.part->joint_bounds[j].empty())
                    box.include(
                        transform(r.world * joint_matrices_[r.first_joint + offset + j], item.part->joint_bounds[j]));
            }
            item.bounds = box;
        } else {
            item.world = r.world * r.nodes[static_cast<std::size_t>(draw.node)];
            if (draw.place >= 0) item.world = item.world * model.places[static_cast<std::size_t>(draw.place)];
            item.bounds = transform(item.world, item.part->bounds);
            if (item.material->wind) {
                const float reach = item.material->reach * largest_scale(item.world);
                item.bounds.min = item.bounds.min - Vec3{reach, reach * 0.5f, reach};
                item.bounds.max = item.bounds.max + Vec3{reach, reach * 0.5f, reach};
            }
        }
        item.previous = r.known ? past_worlds_[past_item] : item.world;
        if (!(item.previous == item.world)) std::atomic_ref(moved_[n]).store(1, std::memory_order_relaxed);
        item.color = {r.tint.x, r.tint.y, r.tint.z, static_cast<float>(mesh.color.a) / 255.0f};
        if (mesh.receive_shadows) item.flags |= kReceivesShadows;
        if (mirrored(item.world)) item.flags |= kMirrored;
        item.casts = mesh.cast_shadows && !item.material->blend;
        item.wetness = std::clamp(mesh.wetness, 0.0f, 1.0f);
        item.distance = dot(item.bounds.center() - view.view.position, view.forward);
        const float distance = distance_to(item.bounds, view.view.position);
        // Pixels per metre, there.
        const float detail = view.orthographic ? pixels : pixels / std::max(distance, view.near_plane);
        bool shown = true;
        if (r.level_start > 0.0f || r.level_end > 0.0f) {
            // Counted from the place where the model stands, so that both levels agree. A part of a model has a node of
            // its own: the numbers are changed so that the shader, which measures from there, finds the same.
            const Vec3 stands = draw.place >= 0 ? column3(item.world, 3) : column3(r.world, 3);
            const float away = length(stands - view.view.position);
            const float ratio =
                draw.place >= 0 ? 1.0f : length(column3(item.world, 3) - view.view.position) / std::max(away, 1e-3f);
            item.level_start = r.level_start * ratio;
            item.level_end = r.level_end * ratio;
            shown = away > r.level_start * 0.9f && (r.level_end <= 0.0f || away < r.level_end);
            const bool mixes =
                (r.level_start > 0.0f && away < r.level_start) || (r.level_end > 0.0f && away > r.level_end * 0.9f);
            if (mixes && !item.material->ground) item.flags |= kPartly;
        }
        // Shadows that are kept are decided where the camera stood when they were made.
        bool casts_there = true;
        if (still_shadows_ > 0.0f) {
            const Vec3 stands = draw.place >= 0 ? column3(item.world, 3) : column3(r.world, 3);
            const float away = length(stands - still_camera_);
            casts_there =
                away >= r.level_start * 0.95f && (r.level_end <= 0.0f || away < r.level_end * 0.95f) &&
                (mesh.draw_distance <= 0.0f || distance_to(item.bounds, still_camera_) <= mesh.draw_distance * reach_);
        }
        const float draw_distance = mesh.draw_distance * reach_, fade_distance = mesh.fade_distance * reach_;
        if (draw_distance > 0.0f && fade_distance > 0.0f) {
            item.fade_end = draw_distance;
            item.fade_scale = 1.0f / fade_distance;
            const float furthest = distance + 2.0f * length(item.bounds.half_size());
            if (furthest > draw_distance - fade_distance && !item.material->ground) item.flags |= kPartly;
        }
        const bool too_far = !shown || (draw_distance > 0.0f && distance > draw_distance);
        if (still_shadows_ > 0.0f ? !casts_there : too_far) item.casts = false;
        if (!too_far) {
            item.in_picture = frustum.intersects(item.bounds) &&
                              2.0f * length(item.bounds.half_size()) * detail >= settings.min_pixels;
        }
        // The simplest mesh whose error is too small to see. Going to a simpler one needs a clear reason, so that a thing
        // at the border does not change back and forth.
        item.scale = largest_scale(item.world);
        const float scale = item.scale * detail;
        if (item.material->cloth) continue;
        const std::vector<MeshLod>& lods = item.part->lods;
        const auto error = [&](std::size_t lod) { return lods[lod].error * scale; };
        std::size_t lod = r.known ? std::min<std::size_t>(past_lods_[past_item], lods.size() - 1) : 0;
        while (lod > 0 && error(lod) >= settings.lod_pixels)
            --lod;
        while (lod + 1 < lods.size() && error(lod + 1) < settings.lod_pixels * (r.known ? 0.75f : 1.0f))
            ++lod;
        item.lod = static_cast<std::uint8_t>(lod);
    }
}

// Whether each of the models that its distances ask for is there: some may still be loading.
bool Extractor::has_all_models(std::size_t first) const {
    const MeshRenderer& mesh = *records_[first].mesh;
    const std::array ends{mesh.lod_distances.x, mesh.lod_distances.y, mesh.lod_distances.z};
    std::size_t wanted = mesh.model.empty() ? 0 : 1;
    for (std::size_t level = 0;
         level < std::min(mesh.lod_models.size(), ends.size()) && ends[level] > (level == 0 ? 0.0f : ends[level - 1]);
         ++level)
        wanted += mesh.lod_models[level].empty() ? 0 : 1;
    std::size_t found = 0;
    for (std::size_t k = first; k < records_.size() && records_[k].entity == records_[first].entity; ++k)
        ++found;
    return found == wanted;
}

void Extractor::feed_field(const Registry& registry) {
    constexpr int kStill = 30;  // pictures
    const bool first = std::exchange(first_picture_, false);
    if (!use_field_) return;
    candidates_.clear();
    for (std::size_t n = 0; n < records_.size(); ++n) {
        const Record& r = records_[n];
        if (r.first_of_entity != n) continue;
        // With all of its models, or not at all.
        std::uint32_t count = 0;
        bool fits = r.mesh->color.a == 255;
        for (std::size_t k = n; k < records_.size() && records_[k].entity == r.entity; ++k) {
            const Record& part = records_[k];
            count += part.items;
            fits &= part.complete && part.first_joint == kNoSkin && (first || part.still >= kStill);
            fits &= part.nodes.data() == part.model->rest_pose.data();  // otherwise moved by an animation
        }
        if (!r.mesh->lod_models.empty()) fits &= has_all_models(n);
        if (!fits) continue;
        // At the start everything counts as standing, unless it is known to move.
        const Transform* now = registry.try_get<Transform>(r.entity);
        const PreviousTransform* before = registry.try_get<PreviousTransform>(r.entity);
        if (!now || (before && !(*now == before->value))) continue;
        const std::span<const Item> items = std::span(scene_.items).subspan(r.first_item, count);
        const bool solid = std::ranges::none_of(items, [&](const Item& i) {
            return i.part && (i.material->blend || (i.material->cloth && still_shadows_ > 0.0f));
        });
        const bool any = std::ranges::any_of(items, [](const Item& i) { return i.part != nullptr; });
        if (solid && any)
            candidates_.push_back(
                {.entity = r.entity, .mesh = r.mesh, .pose = r.pose, .items = items, .reach = reach_});
    }
    field_.offer(registry, candidates_, first);
}

// --- lights ------------------------------------------------------------------------

void Extractor::find_lights(const Registry& registry, const ExtractView& view, const RenderSettings3D& settings) {
    scene_.cascades.clear();
    scene_.local_shadows.clear();
    scene_.shadow_views.clear();
    scene_.lights.clear();
    scene_.cascade_texel = {};
    scene_.light_far = 0;
    wishes_.clear();

    const auto color_of = [&](Color color, float intensity) { return linear(color) * (intensity * view.exposure); };
    struct Sun {
        Entity entity;
        Vec3 to_light;
        Vec3 color;
        bool shadows;
        float brightness;
    };
    std::vector<Sun> suns;
    registry.view<DirectionalLight>().each([&](Entity e, const DirectionalLight& light) {
        if (light.intensity <= 0.0f) return;
        const Vec3 color = color_of(light.color, light.intensity);
        suns.push_back({e, rotate(interpolated_pose(registry, e, alpha_).rotation, {0, 0, 1}), color,
                        light.cast_shadows, color.x + color.y + color.z});
    });
    // One light has the cascades: the brightest with shadows. It comes first.
    std::ranges::sort(suns, [](const Sun& a, const Sun& b) {
        if (a.shadows != b.shadows) return a.shadows;
        if (a.brightness != b.brightness) return a.brightness > b.brightness;
        return a.entity.index < b.entity.index;
    });
    if (suns.size() > kMaxDirectional) suns.resize(kMaxDirectional);
    scene_.directional_count = static_cast<std::uint32_t>(suns.size());
    for (std::size_t i = 0; i < suns.size(); ++i) {
        const bool cascades = i == 0 && suns[i].shadows && settings.shadow_size > 0;
        scene_.directional[i].direction = {suns[i].to_light.x, suns[i].to_light.y, suns[i].to_light.z,
                                           cascades ? 1.0f : 0.0f};
        scene_.directional[i].color = {suns[i].color.x, suns[i].color.y, suns[i].color.z, 0};
        if (cascades) scene_.cascades = make_cascades(view, suns[i].to_light, settings, scene_.cascade_texel);
    }

    const Frustum frustum = Frustum::from_matrix(view.view.view_projection());
    struct Found {
        LightData data;
        Entity entity;
        float importance;
        float half_angle;
        bool shadows;
    };
    std::vector<Found> found;
    const auto add = [&](Entity e, Vec3 position, float range, Vec3 color, float intensity, bool shadows,
                         float half_angle) -> LightData* {
        if (intensity <= 0.0f || range <= 0.0f || !frustum.intersects_sphere(position, range)) return nullptr;
        const float distance = std::max(length(position - view.view.position), range * 0.25f);
        Found& f = found.emplace_back();
        f.entity = e;
        f.importance = range / distance;
        f.half_angle = half_angle;
        f.shadows = shadows;
        f.data.position = position;
        f.data.range = range;
        f.data.color = color;
        return &f.data;
    };
    registry.view<PointLight>().each([&](Entity e, const PointLight& light) {
        add(e, interpolated_pose(registry, e, alpha_).position, light.range, color_of(light.color, light.intensity),
            light.intensity, light.cast_shadows, 0.0f);
    });
    registry.view<SpotLight>().each([&](Entity e, const SpotLight& light) {
        const Pose pose = interpolated_pose(registry, e, alpha_);
        LightData* data = add(e, pose.position, light.range, color_of(light.color, light.intensity), light.intensity,
                              light.cast_shadows, light.outer_angle);
        if (!data) return;
        const float outer = std::cos(to_radians(light.outer_angle));
        const float inner = std::cos(to_radians(std::min(light.inner_angle, light.outer_angle)));
        data->direction = rotate(pose.rotation, {0, 0, -1});
        data->spot_scale = 1.0f / std::max(inner - outer, 1e-4f);
        data->spot_offset = -outer * data->spot_scale;
        data->cone_cos = outer;
        data->cone_sin = std::sin(to_radians(light.outer_angle));
    });
    std::ranges::sort(found, [](const Found& a, const Found& b) {
        return a.importance != b.importance ? a.importance > b.importance : a.entity.index < b.entity.index;
    });
    const auto most = static_cast<std::size_t>(settings.max_lights);
    scene_.lights_left_out = static_cast<int>(found.size() - std::min(found.size(), most));
    if (found.size() > most) found.resize(most);
    for (const Found& f : found) {
        if (f.shadows && settings.local_shadow_size > 0)
            wishes_.push_back({scene_.lights.size(), f.importance, f.half_angle});
        scene_.lights.push_back(f.data);
        scene_.light_far =
            std::max(scene_.light_far, dot(f.data.position - view.view.position, view.forward) + f.data.range);
    }
    make_local_shadows(settings);
    scene_.stats.lights = static_cast<int>(scene_.lights.size() + suns.size());
    scene_.stats.shadow_maps = static_cast<int>(scene_.cascades.size() + scene_.local_shadows.size());
}

// The view is cut into parts by distance, each with its own shadow map. A map covers the sphere around its part, which
// has the same size however the camera turns, and it moves in steps of whole pixels. So the edges of shadows stand
// still when the camera moves. The steps are large, so that a map can often be used again in the next picture.
std::vector<ShadowMap> make_cascades(const ExtractView& view, Vec3 to_light, const RenderSettings3D& settings,
                                     std::array<float, kMaxCascades>& texels) {
    std::vector<ShadowMap> maps;
    const int count = std::clamp(settings.shadow_cascades, 1, static_cast<int>(kMaxCascades));
    const float far_end = settings.shadow_distance;
    const float near_end = std::min(view.near_plane, far_end * 0.5f);
    // Half the size of the view at a distance of 1 metre, or at any distance for an orthographic camera.
    const float half_x = 1.0f / std::max(std::abs(view.view.projection.at(0, 0)), 1e-6f);
    const float half_y = 1.0f / std::max(std::abs(view.view.projection.at(1, 1)), 1e-6f);
    const float k2 = half_x * half_x + half_y * half_y;
    const Mat4 turn = look_along({}, -to_light);
    const float first = std::max(near_end, far_end / 200.0f);  // the first metres need no cascade for each step
    float begin = near_end;
    for (int i = 0; i < count; ++i) {
        const float part = static_cast<float>(i + 1) / static_cast<float>(count);
        const float end = i + 1 == count
                              ? far_end
                              : lerp(first + (far_end - first) * part, first * std::pow(far_end / first, part), 0.85f);
        float middle = 0, radius = 0;
        if (view.orthographic) {
            middle = (begin + end) * 0.5f;
            radius = std::sqrt((end - begin) * (end - begin) * 0.25f + k2);
        } else if (k2 >= (end - begin) / (end + begin)) {
            middle = end;
            radius = end * std::sqrt(k2);
        } else {
            middle = 0.5f * (end + begin) * (1.0f + k2);
            radius = std::sqrt((end - middle) * (end - middle) + end * end * k2);
        }
        const float size = static_cast<float>(settings.shadow_size);
        // Room for the filter, and for moving by less than a step.
        constexpr float kStep = 64;  // pixels
        radius = std::ceil(radius * 16.0f) / 16.0f * size / (size - kStep - 10.0f);
        const float texel = 2.0f * radius / size;
        Vec3 center = transform_point(turn, view.view.position + view.forward * middle);
        const auto snap = [step = texel * kStep](float v) { return std::floor(v / step + 0.5f) * step; };
        center = {snap(center.x), snap(center.y), snap(center.z)};
        // Things between the light and this box are drawn at its near side (depth clamp).
        ShadowMap map;
        const Mat4 projection = Mat4::orthographic(2.0f * radius, 2.0f * radius, 0.0f, 2.0f * radius);
        map.view_projection = projection * Mat4::translation(-(center + Vec3{0, 0, radius})) * turn;
        map.frustum = Frustum::from_matrix(map.view_projection);
        map.frustum.planes[Frustum::Near].distance = Aabb::kInfinity;
        map.size = settings.shadow_size;
        maps.push_back(std::move(map));
        texels[static_cast<std::size_t>(i)] = texel;
        begin = end;
    }
    return maps;
}

// All point and spot lights share one texture, cut into square tiles. Important lights get larger ones. Point lights
// need six.
void Extractor::make_local_shadows(const RenderSettings3D& settings) {
    const int atlas = settings.local_shadow_size;
    scene_.lights_without_shadow = 0;
    if (wishes_.empty()) return;
    struct Tiles {
        ShadowWish wish;
        int size;
    };
    std::vector<Tiles> all;
    const int unit = atlas / 32;  // the smallest tile
    int free = 32 * 32;
    for (const ShadowWish& wish : wishes_) {  // the most important first
        const bool point = wish.half_angle == 0.0f;
        int size = point ? atlas / 8 : atlas / 4;
        if (wish.importance < 0.5f) size /= 2;
        if (wish.importance < 0.1f) size /= 2;
        const int count = point ? 6 : 1;
        while (size > unit && size / unit * (size / unit) * count > free)
            size /= 2;
        const int needed = size / unit * (size / unit) * count;
        if (needed > free || size < 32) {
            ++scene_.lights_without_shadow;
            continue;
        }
        free -= needed;
        all.push_back({wish, size});
    }
    // Large ones first: then a counter along a Z curve always meets a corner that fits.
    std::ranges::stable_sort(all, std::greater{}, &Tiles::size);
    std::uint32_t cursor = 0;
    for (const Tiles& tiles : all) {
        LightData& light = scene_.lights[tiles.wish.light];
        const bool point = tiles.wish.half_angle == 0.0f;
        light.shadow = static_cast<std::int32_t>(scene_.shadow_views.size());
        constexpr std::array<Vec3, 6> kSides{{{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}};
        for (std::size_t side = 0; side < (point ? 6u : 1u); ++side) {
            const auto pick = [](std::uint32_t code) {  // every second bit
                std::uint32_t result = 0;
                for (std::uint32_t bit = 0; bit < 8; ++bit)
                    result |= (code >> (2 * bit) & 1u) << bit;
                return static_cast<int>(result);
            };
            ShadowMap map;
            map.x = pick(cursor) * unit;
            map.y = pick(cursor >> 1) * unit;
            map.size = tiles.size;
            cursor += static_cast<std::uint32_t>(tiles.size / unit * (tiles.size / unit));
            // A border around the real angle, for the filter.
            const float size = static_cast<float>(tiles.size);
            const float border = size / (size - 8.0f);
            const float angle = std::min(tiles.wish.half_angle, 88.0f);
            const float tangent = (point ? 1.0f : std::tan(to_radians(angle))) * border;
            map.view_projection = perspective_square(tangent, std::min(0.05f, light.range * 0.01f)) *
                                  look_along(light.position, point ? kSides[side] : light.direction);
            map.frustum = Frustum::from_matrix(map.view_projection);
            map.center = light.position;
            map.range = light.range;
            const auto whole = static_cast<float>(atlas);
            const float x = static_cast<float>(map.x) / whole, y = static_cast<float>(map.y) / whole;
            ShadowViewData data;
            data.world_to_atlas = clip_to_texture(x, y, size / whole) * map.view_projection;
            const float half = 0.5f / whole;
            data.area = {x + half, y + half, x + size / whole - half, y + size / whole - half};
            data.texel = 2.0f * tangent / size;
            scene_.shadow_views.push_back(data);
            scene_.local_shadows.push_back(std::move(map));
        }
    }
}

// Depth from above around the camera. What is not the highest there stays dry.
void Extractor::make_cover(const Registry& registry, const ExtractView& view) {
    scene_.cover.clear();
    scene_.weather.cover_shape = {};
    if (!scene_.wet) return;
    constexpr int kSize = 1024;  // pixels
    constexpr float kMetres = 96.0f, kDepth = 120.0f, kStep = 12.0f;
    const auto snap = [](float v) { return std::floor(v / kStep + 0.5f) * kStep; };
    // A little ahead, where more of the picture is.
    const Vec3 ahead = view.view.position + view.forward * (kMetres * 0.25f);
    const Vec3 center{snap(ahead.x), snap(view.view.position.y), snap(ahead.z)};
    ShadowMap map;
    map.view_projection = Mat4::orthographic(kMetres, kMetres, 0.0f, kDepth) *
                          Mat4::look_at(center + Vec3{0, kDepth * 0.5f, 0}, center, {0, 0, -1});
    map.frustum = Frustum::from_matrix(map.view_projection);
    map.frustum.planes[Frustum::Near].distance = Aabb::kInfinity;  // higher things count as well (depth clamp)
    map.size = kSize;
    scene_.weather.cover = clip_to_texture(0, 0, 1) * map.view_projection;
    scene_.weather.cover_shape = {1.0f, kMetres / static_cast<float>(kSize), kDepth, static_cast<float>(kSize)};
    scene_.cover.push_back(std::move(map));
    // Rain does not fall on the ground of a lake.
    const GpuModel& plane = resources_.shape(MeshShape::Plane);
    const GpuMaterial* material = resources_.default_material(false);
    if (plane.parts.empty() || !material) return;
    registry.view<Water>().each([&](Entity e, const Water& water) {
        const Pose pose = interpolated_pose(registry, e, alpha_);
        Item& item = scene_.items.emplace_back();
        item.model = &plane;
        item.part = &plane.parts[0];
        item.material = material;
        item.world = item.previous =
            pose.matrix() * Mat4::trs({0, -0.5f * water.wave_height, 0}, {}, {water.size.x, 1, water.size.y});
        item.bounds = transform(item.world, item.part->bounds);
        item.casts = item.cover_only = true;
    });
}

void Extractor::add_decals(const Registry& registry, const ExtractView& view) {
    const GpuModel& box = resources_.shape(MeshShape::Box);
    if (box.parts.empty()) return;
    const Frustum frustum = Frustum::from_matrix(view.view.view_projection());
    registry.view<Decal>().each([&](Entity e, const Decal& decal) {
        if (!decal.visible || decal.material.empty() || decal.color.a == 0) return;
        const Mat4 world = interpolated_pose(registry, e, alpha_).matrix() * Mat4::trs({}, {}, decal.size);
        const Aabb bounds = transform(world, box.parts[0].bounds);
        const float reach = decal.draw_distance * reach_;
        if (!frustum.intersects(bounds)) return;
        if (reach > 0.0f && distance_to(bounds, view.view.position) > reach) return;
        const std::optional<Mat4> back = inverse(world);
        const AssetHandle<MaterialData> handle = assets_.load<MaterialData>(decal.material);
        const std::shared_ptr<const MaterialData> data = handle.share();
        const GpuMaterial* material = data                                   ? resources_.material(data, true)
                                      : handle.state() == AssetState::Failed ? resources_.missing_material(true)
                                                                             : nullptr;
        if (!back || !material) return;
        Item& item = scene_.items.emplace_back();
        item.model = &box;
        item.part = &box.parts[0];
        item.material = material;
        item.world = world;
        item.previous = *back;
        item.bounds = bounds;
        const Vec3 tint = linear(decal.color);
        item.color = {tint.x, tint.y, tint.z, static_cast<float>(decal.color.a) / 255.0f};
        item.flags = kReceivesShadows | kDecal;
        item.decal = item.in_picture = true;
        item.order = decal.order;
        item.level_start = std::cos(to_radians(decal.max_angle));
        if (reach > 0.0f) {
            item.fade_end = reach;
            item.fade_scale = 4.0f / reach;
        }
    });
}

// --- lists of draw calls -------------------------------------------------------------

namespace {

std::uint32_t variant(const Item& item) {
    const std::uint32_t cull = item.material->double_sided ? 0u : item.flags & kMirrored ? 1u : 2u;
    return cull << 1 | (item.skin != kNoSkin ? 1u : 0u);
}
// Equal keys can be drawn together.
std::uint64_t sort_key(const Item& item, bool with_material) {
    const bool partly = (item.flags & kPartly) != 0;
    const bool material = with_material || item.material->mask || item.material->wind || partly;
    const std::uint64_t own = (partly ? 1u : 0u) | (item.wetness > 0.0f ? 2u : 0u);
    return std::uint64_t{variant(item)} << 60 | own << 58 |
           std::uint64_t{material ? item.material->id & 0xFFFFFu : 0u} << 36 |
           std::uint64_t{item.part->id & 0xFFFFFFFu} << 8 | item.lod;
}

std::uint64_t mix(std::uint64_t hash, std::uint64_t v) {
    hash = (hash ^ v) * 0x9FB21C651E98DF25u;
    return hash ^ (hash >> 29);
}
std::uint64_t mix(std::uint64_t hash, std::span<const float> values) {
    for (const float v : values)
        hash = mix(hash, std::uint64_t{std::bit_cast<std::uint32_t>(v)});
    return hash;
}

struct Entry {
    std::uint64_t key;
    std::uint32_t item;
};

void make_batches(std::span<const Entry> entries, const std::vector<Item>& items, DrawList& list,
                  std::vector<std::uint32_t>& instances) {
    for (std::size_t i = 0; i < entries.size(); ++i) {
        if (i == 0 || entries[i].key != entries[i - 1].key)
            list.batches.push_back({.first = &items[entries[i].item],
                                    .begin = static_cast<std::uint32_t>(instances.size()),
                                    .count = 0,
                                    .distance = items[entries[i].item].distance});
        ++list.batches.back().count;
        instances.push_back(entries[i].item);  // the slot is put in later
    }
}

bool has_holes(const Item& item) { return item.material->mask || (item.flags & kPartly) != 0; }

// For lists that only write depth, where the order does not change the result: what has no holes comes first, because
// it hides leaves and grass, whose pixels are expensive to test.
void solid_first(DrawList& list) {
    const auto holes = std::ranges::stable_partition(list.batches, [](const Batch& b) { return !has_holes(*b.first); });
    list.solid = list.batches.size() - holes.size();
}
// The same, and near things before those that they hide.
void near_first(DrawList& list) {
    std::ranges::stable_sort(list.batches, {}, &Batch::distance);
    solid_first(list);
}

// Does this keep the rain away from something? Leaves do not, and neither do people or what they carry.
bool keeps_dry(const Item& item) {
    constexpr float kSmallest = 0.35f;  // metres, half its size from above: some pixels of the map
    if (item.material->mask || item.material->wind || item.skin != kNoSkin) return false;
    const Vec3 half = item.bounds.half_size();
    return std::max(half.x, half.z) >= kSmallest;
}
// Changes when the thing has moved so far that the map from above must be drawn again: a boat on small waves does not
// do that in every picture.
std::uint64_t rough_place(const Item& item) {
    std::uint64_t hash = std::uint64_t{item.part->id} << 32 | item.material->id;
    for (const float corner : {item.bounds.min.x, item.bounds.min.y, item.bounds.min.z, item.bounds.max.x,
                               item.bounds.max.y, item.bounds.max.z})
        hash = mix(hash, static_cast<std::uint64_t>(std::llround(corner / 0.25f)));
    return hash;
}

}  // namespace

void Extractor::make_lists(Vec3 camera) {
    const std::array camera_place{camera.x, camera.y, camera.z};
    std::vector<Item>& items = scene_.items;
    // One list per view, filled on all threads.
    std::vector<ShadowMap*> maps;
    for (ShadowMap& m : scene_.cascades)
        maps.push_back(&m);
    for (ShadowMap& m : scene_.local_shadows)
        maps.push_back(&m);
    for (ShadowMap& m : scene_.cover)
        maps.push_back(&m);
    const std::size_t first_local = scene_.cascades.size(), cover = first_local + scene_.local_shadows.size();
    const std::array still_place{still_camera_.x, still_camera_.y, still_camera_.z};
    const std::array wind_time{scene_.weather.wind.time};
    std::array<std::size_t, kMaxCascades> still_count{};  // so many of the list come first
    enum { Solid, Depth, Transparent, Decals, FirstMap };
    std::vector<std::vector<Entry>> entries(FirstMap + maps.size());
    jobs_.parallel_for(entries.size(), 1, [&](std::size_t begin, std::size_t end) {
        for (std::size_t n = begin; n < end; ++n) {
            std::vector<Entry>& list = entries[n];
            for (std::uint32_t i = 0; i < items.size(); ++i) {
                const Item& item = items[i];
                if (!item.part) continue;
                if (item.decal != (n == Decals)) continue;
                if (n == Decals) {
                    list.push_back({item.material->id, i});
                } else if (n >= FirstMap) {
                    const ShadowMap& map = *maps[n - FirstMap];
                    if (!item.casts || !map.frustum.intersects(item.bounds)) continue;
                    if (map.range > 0.0f && distance_to(item.bounds, map.center) > map.range) continue;
                    if (n - FirstMap == cover ? !keeps_dry(item) : item.cover_only) continue;
                    list.push_back({sort_key(item, false), i});
                } else if (item.in_picture && item.material->blend == (n == Transparent)) {
                    list.push_back({sort_key(item, n != Depth), i});
                }
            }
            if (n == Decals) {
                std::ranges::sort(list, [&](const Entry& a, const Entry& b) {
                    const int oa = items[a.item].order, ob = items[b.item].order;
                    return oa != ob ? oa < ob : a.item < b.item;
                });
            } else if (n == Transparent) {
                std::ranges::sort(list, [&](const Entry& a, const Entry& b) {
                    const float da = items[a.item].distance, db = items[b.item].distance;
                    return da != db ? da > db : a.item < b.item;
                });
            } else if (n == Depth) {
                std::ranges::sort(list, [&](const Entry& a, const Entry& b) {
                    if (a.key != b.key) return a.key < b.key;
                    const float da = items[a.item].distance, db = items[b.item].distance;
                    return da != db ? da < db : a.item < b.item;
                });
            } else {
                std::ranges::sort(list, [](const Entry& a, const Entry& b) {
                    return a.key != b.key ? a.key < b.key : a.item < b.item;
                });
            }
            if (n < FirstMap) continue;
            ShadowMap& map = *maps[n - FirstMap];
            if (n - FirstMap == cover) {
                map.contents = mix(field_.size() > 0 ? field_.version() : 0, map.view_projection.m);
                for (const Entry& entry : list)
                    map.contents = mix(map.contents, rough_place(items[entry.item]));
                continue;
            }
            const bool sun = n - FirstMap < first_local;
            map.contents = mix(field_.size() > 0 ? field_.version() : 0, map.view_projection.m);
            if (field_.size() > 0 && field_.depends_on_camera())
                map.contents = mix(map.contents, sun && still_shadows_ > 0.0f ? still_place : camera_place);
            // Shadows far away do not move with the wind: the maps would never stay as they are.
            const bool moves =
                wind_shadows_ && (n - FirstMap < 2 || (n - FirstMap >= first_local && n - FirstMap < cover));
            if (moves && field_.windy()) map.contents = mix(map.contents, wind_time);
            const bool splits = sun && still_shadows_ > 0.0f && !(moves && field_.windy());
            std::size_t still = list.size();
            if (splits) {
                const auto moving = std::ranges::stable_partition(list, [&](const Entry& entry) {
                    const Item& item = items[entry.item];
                    // Leaves move so little that their shadow may stand still; that of cloth would leave its foot.
                    return !item.moves && !(moves && item.material->wind) && !item.material->cloth;
                });
                still = still_count[n - FirstMap] = list.size() - moving.size();
            }
            // Sums, because the order does not matter in a map, and it is another one when something comes to rest.
            // What stands still counts without its level of detail, which is hardly seen in a shadow and changes often.
            std::uint64_t all = map.contents, standing = map.contents;
            for (std::size_t i = 0; i < list.size(); ++i) {
                const Item& item = items[list[i].item];
                std::uint64_t hash = mix(mix(0, list[i].key), item.world.m);
                if (item.material->mask) hash = mix(hash, std::array{item.color.w});
                if (moves && item.material->wind) hash = mix(hash, wind_time);
                for (std::uint32_t row = 0; item.skin != kNoSkin && row < item.skin_rows; ++row) {
                    const Vec4& v = scene_.skin_rows[item.skin + row];
                    hash = mix(hash, std::array{v.x, v.y, v.z, v.w});
                }
                all += hash;
                if (splits && i < still)
                    standing +=
                        mix(mix(mix(0, list[i].key & ~std::uint64_t{0xFF}), item.world.m), std::array{item.color.w});
            }
            map.contents = all;
            if (splits) map.still_contents = standing | 1;  // never 0
        }
    });

    scene_.instances.clear();
    for (DrawList* list : {&scene_.solid, &scene_.solid_depth, &scene_.transparent, &scene_.decals})
        list->batches.clear();
    make_batches(entries[Solid], items, scene_.solid, scene_.instances);
    make_batches(entries[Depth], items, scene_.solid_depth, scene_.instances);
    near_first(scene_.solid_depth);
    make_batches(entries[Transparent], items, scene_.transparent, scene_.instances);
    make_batches(entries[Decals], items, scene_.decals, scene_.instances);
    // A map that would look the same again stays as it is.
    std::vector<DrawnMap> now;
    for (std::size_t i = 0; i < maps.size(); ++i) {
        ShadowMap& map = *maps[i];
        const bool alone = i < first_local || i >= cover;  // a texture or a layer of its own
        now.push_back(
            {map.x, alone ? -1 - static_cast<int>(i < first_local ? i : 100) : map.y, map.size, map.contents});
        map.unchanged = std::ranges::find(drawn_maps_, now.back()) != drawn_maps_.end();
        std::span<const Entry> list = entries[FirstMap + i];
        if (i < first_local) {
            StillMap& kept = still_maps_[i];
            const bool again = kept.seen == map.still_contents, was_calm = kept.same >= 3;
            kept.seen = map.still_contents;
            kept.same = again ? kept.same + 1 : 0;
            if (map.unchanged) continue;
            if (map.still_contents != 0) {
                // While they change in every picture, as in a flight, they are not drawn for keeping.
                if (kept.drawn == map.still_contents) {
                    map.still = ShadowMap::Still::Keep;
                } else if (again || was_calm) {
                    map.still = ShadowMap::Still::Draw;
                    kept.drawn = map.still_contents;
                }
                make_batches(list.subspan(still_count[i]), items, map.moving, scene_.instances);
                solid_first(map.moving);
                list = list.first(map.still == ShadowMap::Still::Keep ? 0 : still_count[i]);
            }
        }
        if (map.unchanged) continue;
        make_batches(list, items, map.list, scene_.instances);
        solid_first(map.list);
        if (i < cover) ++scene_.stats.shadow_maps_drawn;
    }
    drawn_maps_ = std::move(now);

    // Only what is drawn somewhere goes to the graphics card.
    std::vector<bool> used(items.size(), false);
    for (const std::uint32_t i : scene_.instances)
        used[i] = true;
    scene_.objects.clear();
    for (std::size_t i = 0; i < items.size(); ++i) {
        Item& item = items[i];
        if (!item.part) continue;
        if (!item.cover_only) ++(item.in_picture ? scene_.stats.objects : scene_.stats.culled);
        if (!used[i]) continue;
        item.slot = static_cast<std::uint32_t>(scene_.objects.size());
        ObjectData& object = scene_.objects.emplace_back();
        to_rows(item.world, object.world);
        to_rows(item.previous, object.previous);
        object.color = item.color;
        object.skin = item.skin;
        object.previous_skin = item.previous_skin;
        object.flags = item.flags;
        object.fade_end = item.fade_end;
        object.fade_scale = item.fade_scale;
        object.wetness = item.wetness;
        object.level_start = item.level_start;
        object.level_end = item.level_end;
    }
    for (std::uint32_t& instance : scene_.instances)
        instance = items[instance].slot;
}

}  // namespace maze::scene

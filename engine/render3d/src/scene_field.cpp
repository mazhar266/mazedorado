#include "scene_field.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <unordered_map>
#include <utility>

#include "maze/core/log.hpp"
#include "scene_extract.hpp"
#include "shaders/cull.hpp"

namespace maze::scene {
namespace {

using gpu::BindGroupEntry;
using gpu::BindingType;
using gpu::BufferUsage;
using gpu::State;

constexpr std::size_t kSmallestGroup = 16;  // fewer equal objects are not worth draw calls of their own
constexpr std::size_t kManyNew = 1000;      // so many new objects are taken at once; fewer ones wait
constexpr int kLongestWait = 120;           // pictures

bool may_dissolve(const Item& item) {
    return (item.fade_end > 0.0f || item.level_start > 0.0f || item.level_end > 0.0f) && !item.material->ground;
}
// Equal keys are drawn together.
std::uint64_t group_key(const Item& item) {
    const std::uint64_t side = item.material->double_sided ? 0u : (item.flags & kMirrored) != 0 ? 1u : 2u;
    const std::uint64_t own = (may_dissolve(item) ? 1u : 0u) | (item.wetness > 0.0f ? 2u : 0u);
    return side << 62 | own << 60 | std::uint64_t{item.material->id & 0xFFFFFFFu} << 32 | item.part->id;
}

}  // namespace

void CullView::set_planes(const Frustum& frustum) {
    for (std::size_t i = 0; i < 6; ++i) {
        const Plane& p = frustum.planes[i];
        planes[i] = {p.normal.x, p.normal.y, p.normal.z, p.distance};
        if (!(std::abs(p.distance) < 1e30f)) planes[i] = {0, 0, 0, 1};  // accepts everything
    }
}

Field::~Field() {
    free_buffers();
    if (pipeline_) device_.destroy(pipeline_);
}

Result<void> Field::init() {
    const auto binding = [](BindingType type, std::uint32_t slot) { return gpu::Binding{.type = type, .slot = slot}; };
    const Result<gpu::PipelineLayout> layout = device_.create_pipeline_layout(
        {.groups = {{{binding(BindingType::ConstantBuffer, 0), binding(BindingType::StructuredBuffer, 0),
                      binding(BindingType::StructuredBuffer, 1), binding(BindingType::StorageBuffer, 0),
                      binding(BindingType::StorageBuffer, 1), binding(BindingType::StorageBuffer, 2)}}},
         .name = "culling"});
    if (!layout) return Error{layout.error()};
    layout_ = layout.value();
    const Result<gpu::Pipeline> pipeline =
        device_.create_compute_pipeline({.layout = layout_, .shader = shaders::cull::cullMain, .name = "culling"});
    if (!pipeline) return Error{pipeline.error()};
    pipeline_ = pipeline.value();
    return {};
}

void Field::free_buffers() {
    for (gpu::Buffer* b : {&objects_, &cull_objects_, &cull_groups_, &template_, &levels_, &results_[0].commands,
                           &results_[0].visible, &results_[1].commands, &results_[1].visible}) {
        if (*b) device_.destroy(*b);
        *b = {};
    }
}

void Field::clear() {
    if (inside_.empty() && count_ == 0) return;
    for (const std::uint32_t i : inside_)
        members_[i] = {};
    inside_.clear();
    stored_.clear();
    draws_.clear();
    free_buffers();
    count_ = groups_ = commands_ = 0;
    left_ = 0;
    distances_ = windy_ = false;
    ++version_;
}

void Field::begin(bool on) {
    if (!on || resources_.epoch() != epoch_) clear();  // a model or a material is not what it was
    // The renderer has not asked for these since they are here. A picture in them may be new.
    for (const Draw& draw : draws_)
        resources_.refresh(*draw.material);
    if (resources_.epoch() != epoch_) clear();
    epoch_ = resources_.epoch();
    ++waited_;
}

bool Field::keeps(const Registry& registry, float alpha, Entity e, const MeshRenderer& mesh) {
    if (e.index >= members_.size()) return false;
    Member& m = members_[e.index];
    if (!(m.entity == e) || !(m.mesh == mesh)) return false;
    if (m.parented != static_cast<bool>(registry.parent(e))) return false;
    if (m.parented) {
        if (!(m.pose == interpolated_pose(registry, e, alpha))) return false;
    } else {
        const Transform* transform = registry.try_get<Transform>(e);
        const PreviousTransform* previous = registry.try_get<PreviousTransform>(e);
        if (!transform || !(*transform == m.transform) || (previous && !(previous->value == m.transform))) return false;
    }
    m.seen = true;
    return true;
}

void Field::end() {
    std::size_t kept = 0;
    for (const std::uint32_t i : inside_) {
        Member& m = members_[i];
        if (std::exchange(m.seen, false)) {
            inside_[kept++] = i;
            continue;
        }
        for (std::uint32_t n = m.first; n < m.first + m.count; ++n) {
            Stored& stored = stored_[n];
            stored.cull.flags = 0;
            ++left_;
        }
        const std::uint32_t first = m.first, count = m.count;
        m = {};
        ++version_;
        // The parts of one entity are next to each other in stored_, but not in the buffer.
        for (std::uint32_t n = first; n < first + count; ++n) {
            const std::uint32_t slot = stored_[n].slot;
            const Result<void> r = device_.update_buffer(cull_objects_, std::uint64_t{slot} * sizeof(CullObject),
                                                         std::as_bytes(std::span(&stored_[n].cull, 1)));
            if (!r) log::error("3D renderer: {}", r.error());
        }
    }
    inside_.resize(kept);
    if (kept == 0) clear();
}

void Field::offer(const Registry& registry, std::span<const Candidate> candidates, bool now) {
    // Only what has enough company.
    std::unordered_map<std::uint64_t, std::size_t> company;
    for (const Stored& s : stored_)
        if (s.cull.flags != 0) ++company[s.key];
    for (const Candidate& c : candidates)
        for (const Item& item : c.items)
            if (item.part) ++company[group_key(item)];
    std::vector<const Candidate*> taken;
    std::size_t fresh = 0;
    for (const Candidate& c : candidates) {
        const bool all = std::ranges::all_of(
            c.items, [&](const Item& item) { return !item.part || company[group_key(item)] >= kSmallestGroup; });
        if (!all) continue;
        taken.push_back(&c);
        fresh += c.items.size();
    }
    const bool many_left = left_ > stored_.size() / 4 + kManyNew;
    if (!many_left && (fresh == 0 || (!now && fresh < kManyNew && waited_ < kLongestWait))) return;

    // Those that are still here, without gaps, and then the new ones.
    std::vector<Stored> stored;
    stored.reserve(stored_.size() + fresh);
    for (const std::uint32_t i : inside_) {
        Member& m = members_[i];
        const auto first = static_cast<std::uint32_t>(stored.size());
        stored.insert(stored.end(), stored_.begin() + m.first, stored_.begin() + m.first + m.count);
        m.first = first;
    }
    for (const Candidate* c : taken) {
        if (members_.size() <= c->entity.index) members_.resize(c->entity.index + 1);
        Member& m = members_[c->entity.index];
        m.entity = c->entity;
        m.mesh = *c->mesh;
        m.parented = static_cast<bool>(registry.parent(c->entity));
        m.pose = c->pose;
        if (const Transform* t = registry.try_get<Transform>(c->entity)) m.transform = *t;
        m.first = static_cast<std::uint32_t>(stored.size());
        for (const Item& item : c->items) {
            if (!item.part) continue;
            Stored s;
            to_rows(item.world, s.object.world);
            to_rows(item.world, s.object.previous);
            s.object.color = item.color;
            s.object.flags = item.flags | (may_dissolve(item) ? kPartly : 0u);
            s.object.fade_end = item.fade_end;
            s.object.fade_scale = item.fade_scale;
            s.object.wetness = item.wetness;
            s.object.level_start = item.level_start;
            s.object.level_end = item.level_end;
            s.cull.center = item.bounds.center();
            s.cull.half_size = item.bounds.half_size();
            s.cull.scale = item.scale;
            s.cull.draw_distance = c->mesh->draw_distance * c->reach;
            s.cull.level_start = item.level_start;
            s.cull.level_end = item.level_end;
            s.cull.flags = 1u | (c->mesh->cast_shadows ? 2u : 0u);
            s.model = item.model;
            s.part = item.part;
            s.material = item.material;
            s.key = group_key(item);
            s.entity = c->entity.index;
            stored.push_back(s);
        }
        m.count = static_cast<std::uint32_t>(stored.size()) - m.first;
        inside_.push_back(c->entity.index);
    }
    stored_ = std::move(stored);
    if (const Result<void> r = build(); !r) {
        log::error("3D renderer, objects on the graphics card: {}", r.error());
        clear();
    }
    epoch_ = resources_.epoch();
}

Result<void> Field::build() {
    free_buffers();
    draws_.clear();
    ++version_;
    waited_ = 0;
    left_ = 0;
    count_ = static_cast<std::uint32_t>(stored_.size());
    std::vector<std::uint32_t> order(stored_.size());
    for (std::uint32_t i = 0; i < order.size(); ++i)
        order[i] = i;
    std::ranges::stable_sort(order, {}, [&](std::uint32_t i) { return stored_[i].key; });

    std::vector<ObjectData> objects;
    std::vector<CullObject> cull;
    std::vector<CullGroup> groups;
    std::vector<gpu::DrawIndexedArguments> commands;
    objects.reserve(order.size());
    cull.reserve(order.size());
    std::uint32_t places = 0;
    distances_ = std::ranges::any_of(stored_, [](const Stored& s) {
        return s.cull.draw_distance > 0.0f || s.cull.level_start > 0.0f || s.cull.level_end > 0.0f;
    });
    windy_ = std::ranges::any_of(stored_, [](const Stored& s) { return s.material->wind && (s.cull.flags & 2u) != 0; });
    for (std::size_t begin = 0; begin < order.size();) {
        const Stored& first = stored_[order[begin]];
        std::size_t end = begin;
        while (end < order.size() && stored_[order[end]].key == first.key)
            ++end;
        CullGroup& group = groups.emplace_back();
        group.first_command = static_cast<std::uint32_t>(commands.size());
        group.lods = static_cast<std::uint32_t>(std::min(first.part->lods.size(), kMaxLods));
        if (first.material->full_mesh) group.lods = 1;
        group.first_place = places;
        group.room = static_cast<std::uint32_t>(end - begin);
        for (std::uint32_t l = 0; l < group.lods; ++l) {
            const MeshLod& lod = first.part->lods[l];
            group.error[l] = lod.error;
            commands.push_back({.index_count = lod.index_count,
                                .instance_count = 0,
                                .first_index = lod.first_index,
                                .vertex_offset = first.part->vertex_offset});
        }
        places += group.room * group.lods;
        draws_.push_back({.model = first.model,
                          .part = first.part,
                          .material = first.material,
                          .mirrored = (first.object.flags & kMirrored) != 0,
                          .partly = (first.object.flags & kPartly) != 0,
                          .wet = first.object.wetness > 0.0f,
                          .first_command = group.first_command,
                          .first_place = group.first_place,
                          .room = group.room,
                          .lods = group.lods});
        for (; begin < end; ++begin) {
            Stored& s = stored_[order[begin]];
            s.cull.group = static_cast<std::uint32_t>(groups.size() - 1);
            s.slot = static_cast<std::uint32_t>(objects.size());
            objects.push_back(s.object);
            cull.push_back(s.cull);
        }
    }
    groups_ = static_cast<std::uint32_t>(groups.size());
    commands_ = static_cast<std::uint32_t>(commands.size());
    if (count_ == 0) return {};

    const auto make = [&](gpu::Buffer& target, BufferUsage usage, std::uint64_t size, std::span<const std::byte> data,
                          const char* name) -> Result<void> {
        const Result<gpu::Buffer> buffer = device_.create_buffer({.size = size, .usage = usage, .name = name}, data);
        if (!buffer) return Error{buffer.error()};
        target = buffer.value();
        return {};
    };
    const auto from = [&](gpu::Buffer& target, BufferUsage usage, const auto& data, const char* name) {
        const std::span<const std::byte> bytes = std::as_bytes(std::span(data));
        return make(target, usage, bytes.size(), bytes, name);
    };
    const std::vector<std::uint32_t> no_levels(count_, ~0u);
    if (Result<void> r = from(objects_, BufferUsage::ShaderRead, objects, "standing objects"); !r) return r;
    if (Result<void> r = from(cull_objects_, BufferUsage::ShaderRead, cull, "culling objects"); !r) return r;
    if (Result<void> r = from(cull_groups_, BufferUsage::ShaderRead, groups, "culling groups"); !r) return r;
    if (Result<void> r = from(template_, BufferUsage::ShaderRead, commands, "empty draws"); !r) return r;
    if (Result<void> r = from(levels_, BufferUsage::ShaderWrite, no_levels, "levels of detail"); !r) return r;
    for (Culled& result : results_) {
        if (Result<void> r = make(result.commands, BufferUsage::Indirect | BufferUsage::ShaderWrite,
                                  commands.size() * sizeof(gpu::DrawIndexedArguments), {}, "draws");
            !r)
            return r;
        if (Result<void> r = make(result.visible, BufferUsage::Vertex | BufferUsage::ShaderWrite,
                                  std::uint64_t{places} * sizeof(std::uint32_t), {}, "visible objects");
            !r)
            return r;
    }
    return {};
}

Result<void> Field::cull(gpu::CommandList& commands, CullView view, Target target) {
    const Culled& result = results_[target];
    view.count = count_;
    const Result<gpu::BufferBinding> constants = device_.transient_constants(view);
    if (!constants) return Error{constants.error()};
    const std::array entries{
        BindGroupEntry::constants(0, constants.value()),
        BindGroupEntry::structured(0, {.buffer = cull_objects_, .stride = sizeof(CullObject)}),
        BindGroupEntry::structured(1, {.buffer = cull_groups_, .stride = sizeof(CullGroup)}),
        BindGroupEntry::storage(0, gpu::BufferBinding{result.commands, 0, 0, sizeof(gpu::DrawIndexedArguments)}),
        BindGroupEntry::storage(1, gpu::BufferBinding{result.visible, 0, 0, sizeof(std::uint32_t)}),
        BindGroupEntry::storage(2, gpu::BufferBinding{levels_, 0, 0, sizeof(std::uint32_t)})};
    const Result<gpu::BindGroup> group = device_.transient_bind_group(layout_, 1, entries);
    if (!group) return Error{group.error()};
    commands.transition(template_, State::CopySource);
    commands.transition(result.commands, State::CopyDestination);
    commands.copy_buffer(result.commands, 0, template_, 0,
                         std::uint64_t{commands_} * sizeof(gpu::DrawIndexedArguments));
    commands.transition(objects_, State::ShaderReadGraphics);
    commands.transition(cull_objects_, State::ShaderReadCompute);
    commands.transition(cull_groups_, State::ShaderReadCompute);
    commands.transition(levels_, State::ShaderWriteCompute);
    commands.transition(result.commands, State::ShaderWriteCompute);
    commands.transition(result.visible, State::ShaderWriteCompute);
    commands.set_pipeline(pipeline_);
    commands.bind_group(1, group.value());
    commands.dispatch({(count_ + 63) / 64, 1, 1});
    commands.transition(result.commands, State::IndirectBuffer);
    commands.transition(result.visible, State::VertexBuffer);
    return {};
}

}  // namespace maze::scene

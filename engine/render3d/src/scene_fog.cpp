#include "scene_fog.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numeric>

#include "maze/ecs/hierarchy.hpp"
#include "shaders/volume.hpp"

namespace maze::scene {

using gpu::BindGroupEntry;
using gpu::BindingType;
using gpu::State;

namespace {

constexpr std::size_t kMaxBoxes = 32;
constexpr float kNearSlice = 0.3f;  // metres; the first slice reaches from the camera to a little behind this

struct Grid {
    int area, slices;  // cells of one slice, in the shape of the picture
};
Grid grid_of(int quality) {
    switch (quality) {
    case 1: return {96 * 54, 48};
    case 2: return {160 * 90, 64};
    default: return {240 * 135, 96};
    }
}
float halton(std::uint32_t index, std::uint32_t base) {
    float result = 0, part = 1;
    for (; index > 0; index /= base) {
        part /= static_cast<float>(base);
        result += part * static_cast<float>(index % base);
    }
    return result;
}

}  // namespace

VolumetricFog::~VolumetricFog() {
    release();
    for (const gpu::Pipeline p : {light_pipeline_, sum_pipeline_})
        if (p) device_.destroy(p);
}

std::uint64_t VolumetricFog::memory() const {
    std::uint64_t sum = 0;
    for (const gpu::Texture t : cells_)
        sum += texture_bytes(device_, t);
    return sum;
}

void VolumetricFog::release() {
    for (gpu::Texture& t : cells_) {
        if (t) device_.destroy(t);
        t = {};
    }
    x_ = y_ = z_ = 0;
    valid_ = false;
}

Result<void> VolumetricFog::init(const gpu::BindGroupLayout& light) {
    using B = BindingType;
    const auto binding = [](B type, std::uint32_t slot) { return gpu::Binding{.type = type, .slot = slot}; };
    Result<gpu::PipelineLayout> layout = device_.create_pipeline_layout(
        {.groups = {{{binding(B::ConstantBuffer, 0), binding(B::ConstantBuffer, 1)}},
                    {{binding(B::StructuredBuffer, 0), binding(B::Texture, 1), binding(B::StorageTexture, 0)}},
                    light},
         .name = "fog"});
    if (!layout) return Error{layout.error()};
    layout_ = layout.value();
    for (const auto& [target, code] : {std::pair{&light_pipeline_, &shaders::volume::fogLight},
                                       std::pair{&sum_pipeline_, &shaders::volume::fogSum}}) {
        Result<gpu::Pipeline> made =
            device_.create_compute_pipeline({.layout = layout_, .shader = *code, .name = code->entry});
        if (!made) return Error{made.error()};
        *target = made.value();
    }
    return {};
}

Result<void> VolumetricFog::resize(int x, int y, int z) {
    if (x == x_ && y == y_ && z == z_) return {};
    release();
    for (gpu::Texture& t : cells_) {
        Result<gpu::Texture> made =
            device_.create_texture({.type = gpu::TextureType::Texture3D,
                                    .format = gpu::Format::RGBA16Float,
                                    .width = x,
                                    .height = y,
                                    .depth = z,
                                    .usage = gpu::TextureUsage::ShaderRead | gpu::TextureUsage::ShaderWrite,
                                    .name = "light in the fog"});
        if (!made) return Error{made.error()};
        t = made.value();
    }
    x_ = x;
    y_ = y;
    z_ = z;
    return {};
}

Result<void> VolumetricFog::prepare(const Registry& registry, const ExtractView& view, float alpha,
                                    const Environment& environment, const RenderSettings3D& settings,
                                    FrameConstants& frame) {
    frame.fog_shape = {environment.fog_height,
                       environment.fog_fade_height > 0.0f ? 1.0f / environment.fog_fade_height : 0.0f,
                       environment.fog_forward, 0};
    const bool sun = environment.fog_light > 0.0f && environment.fog_density > 0.0f && frame.directional_count > 0;
    const Vec4 color = frame.directional[0].color;
    frame.fog_sun =
        sun ? Vec4{color.x * environment.fog_light, color.y * environment.fog_light, color.z * environment.fog_light, 1}
            : Vec4{};
    frame.fog_cells = {};

    boxes_.clear();
    active_ = false;
    if (settings.volumetric_fog > 0) {
        const Frustum frustum = Frustum::from_matrix(view.view.view_projection());
        struct Found {
            Box box;
            float distance;
        };
        std::vector<Found> found;
        registry.view<FogVolume>().each([&](Entity e, const FogVolume& fog) {
            if (!fog.active || fog.density <= 0.0f) return;
            const Pose pose = interpolated_pose(registry, e, alpha);
            Found f;
            f.box.half_size = {std::abs(fog.size.x * pose.scale.x) * 0.5f, std::abs(fog.size.y * pose.scale.y) * 0.5f,
                               std::abs(fog.size.z * pose.scale.z) * 0.5f};
            if (!frustum.intersects_sphere(pose.position, length(f.box.half_size))) return;
            const std::optional<Mat4> inside = inverse(Mat4::trs(pose.position, pose.rotation, {1, 1, 1}));
            if (!inside) return;
            to_rows(*inside, f.box.rows);
            f.box.edge = std::max(fog.softness, 0.01f);
            f.box.color = linear(fog.color) * (environment.sky_intensity * view.exposure);
            f.box.density = fog.density;
            f.distance = length(pose.position - view.view.position);
            found.push_back(f);
        });
        std::ranges::stable_sort(found, {}, &Found::distance);
        if (found.size() > kMaxBoxes) found.resize(kMaxBoxes);
        for (const Found& f : found)
            boxes_.push_back(f.box);
        active_ = sun || !boxes_.empty() ||
                  (environment.fog_density > 0.0f && (environment.fog_light > 0.0f || environment.fog_noise > 0.0f));
    }
    if (!active_) {
        valid_ = false;
        return {};
    }

    const Grid grid = grid_of(settings.volumetric_fog);
    const float shape = static_cast<float>(view.width) / static_cast<float>(std::max(view.height, 1));
    const int x = std::clamp(static_cast<int>(std::lround(std::sqrt(static_cast<float>(grid.area) * shape))), 16, 480);
    const int y = std::clamp(grid.area / x, 16, 480);
    if (Result<void> r = resize(x, y, grid.slices); !r) return r;

    Constants& c = constants_;
    const float far_end = std::max(settings.volumetric_fog_distance, 1.0f);
    const float range = std::log2(far_end / kNearSlice);
    if (range != c.range) valid_ = false;
    // A flash, or a light that goes on: the light of the last pictures would only be in the way.
    const Vec3 now{color.x / view.exposure, color.y / view.exposure, color.z / view.exposure};
    const float bright = now.x + now.y + now.z, before = last_sun_.x + last_sun_.y + last_sun_.z;
    if (std::max(bright, before) > 1.5f * std::min(bright, before) + 0.01f) valid_ = false;
    last_sun_ = now;

    c.previous_view_projection = last_view_projection_;
    c.previous_camera = last_camera_;
    const bool half = settings.volumetric_fog == 1;  // each picture finds the light of one half of the cells
    c.previous_camera.w = half ? 1.0f : 0.0f;
    c.previous_forward = last_forward_;
    c.previous_forward.w = view.exposure / std::max(last_exposure_, 1e-30f);
    c.cells[0] = static_cast<std::uint32_t>(x_);
    c.cells[1] = static_cast<std::uint32_t>(y_);
    c.cells[2] = static_cast<std::uint32_t>(z_);
    c.cells[3] = static_cast<std::uint32_t>(boxes_.size());
    const std::uint32_t step = (half ? number_ / 2 : number_) % 16 + 1;  // both halves get all places
    c.shift = {halton(step, 2) - 0.5f, halton(step, 3) - 0.5f, halton(step, 5) - 0.5f, valid_ ? 1.0f : 0.0f};
    c.drift = {drift_.x, drift_.y, drift_.z, 1.0f / std::max(environment.fog_noise_size, 0.01f)};
    c.begin = kNearSlice;
    c.range = range;
    c.light = environment.fog_light;
    c.noise = environment.fog_noise;
    const auto slices = static_cast<float>(z_);
    frame.fog_cells = {1.0f / range, -std::log2(kNearSlice) / range - 0.5f / slices, far_end,
                       kNearSlice * std::exp2(range / slices)};

    Result<gpu::BufferBinding> constants = device_.transient_constants(c);
    if (!constants) return Error{constants.error()};
    constants_binding_ = constants.value();
    const std::uint64_t size = std::max<std::size_t>(boxes_.size(), 1) * sizeof(Box);
    Result<gpu::TransientData> memory =
        device_.transient(size, std::lcm(std::uint64_t{256}, std::uint64_t{sizeof(Box)}));
    if (!memory) return Error{memory.error()};
    std::ranges::fill(memory.value().bytes, std::byte{0});
    if (!boxes_.empty()) std::memcpy(memory.value().bytes.data(), boxes_.data(), boxes_.size() * sizeof(Box));
    boxes_binding_ = {memory.value().buffer, memory.value().offset, size, sizeof(Box)};
    return {};
}

GraphTexture VolumetricFog::add_passes(RenderGraph& graph, const Inputs& inputs) {
    const std::size_t now = number_ & 1;
    const GraphTexture old_id = graph.import("light in the last fog", cells_[1 - now], !valid_);
    const GraphTexture new_id = graph.import("light in the fog", cells_[now], true);
    const GraphTexture sum_id = graph.create({.type = gpu::TextureType::Texture3D,
                                              .format = gpu::Format::RGBA16Float,
                                              .width = x_,
                                              .height = y_,
                                              .depth = z_,
                                              .name = "fog"});
    const auto run = [this, inputs](PassContext& pass, gpu::Pipeline pipeline, gpu::Texture from, gpu::Texture to,
                                    gpu::DispatchArguments groups) {
        const std::array settings{BindGroupEntry::constants(0, inputs.frame),
                                  BindGroupEntry::constants(1, constants_binding_)};
        const std::array textures{BindGroupEntry::structured(0, boxes_binding_),
                                  BindGroupEntry::sampled(1, {.texture = from}),
                                  BindGroupEntry::storage(0, gpu::TextureView{.texture = to})};
        const Result<gpu::BindGroup> frame_group = device_.transient_bind_group(layout_, 1, settings);
        const Result<gpu::BindGroup> group = device_.transient_bind_group(layout_, 2, textures);
        const Result<gpu::BindGroup> light = inputs.light_group(pass, layout_);
        if (!check(frame_group, "fog") || !check(group, "fog") || !check(light, "fog")) return;
        pass.commands.set_pipeline(pipeline);
        pass.commands.bind_group(1, frame_group.value());
        pass.commands.bind_group(2, group.value());
        pass.commands.bind_group(3, light.value());
        pass.commands.dispatch(groups);
    };
    const auto groups = [](int size, int group) { return static_cast<std::uint32_t>((size + group - 1) / group); };
    {
        auto pass = graph.add_pass("fog light");
        for (const GraphTexture t : inputs.textures)
            pass.read(t, State::ShaderReadCompute);
        for (const GraphBuffer b : inputs.buffers)
            pass.read(b, State::ShaderReadCompute);
        if (valid_) pass.read(old_id, State::ShaderReadCompute);
        pass.write(new_id, State::ShaderWriteCompute);
        const bool valid = valid_;
        pass.run([=, this](PassContext& p) {
            // Without a last picture the shader does not look at it, but something must be bound.
            run(p, light_pipeline_, valid ? p.texture(old_id) : inputs.nothing, p.texture(new_id),
                {groups(x_, 4), groups(y_, 4), groups(z_, 4)});
        });
    }
    {
        auto pass = graph.add_pass("fog");
        for (const GraphTexture t : inputs.textures)
            pass.read(t, State::ShaderReadCompute);
        for (const GraphBuffer b : inputs.buffers)
            pass.read(b, State::ShaderReadCompute);
        pass.read(new_id, State::ShaderReadCompute).write(sum_id, State::ShaderWriteCompute);
        pass.run([=, this](PassContext& p) {
            run(p, sum_pipeline_, p.texture(new_id), p.texture(sum_id), {groups(x_, 8), groups(y_, 8), 1});
        });
    }
    return sum_id;
}

void VolumetricFog::finished(const ExtractView& view) {
    ++number_;
    valid_ = active_;
    unused_ = active_ ? 0 : unused_ + 1;
    if (unused_ == kKeepUnused) release();
    last_view_projection_ = view.view.view_projection();
    const Vec3 p = view.view.position, f = view.forward;
    last_camera_ = {p.x, p.y, p.z, 0};
    last_forward_ = {f.x, f.y, f.z, 0};
    last_exposure_ = view.exposure;
}

}  // namespace maze::scene

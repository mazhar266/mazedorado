#include "scene_water.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include "maze/ecs/hierarchy.hpp"
#include "shaders/below_water.hpp"
#include "shaders/water.hpp"

namespace maze::scene {

using gpu::BindGroupEntry;
using gpu::BindingType;
using gpu::Format;
using gpu::State;

namespace {

constexpr double kRingLife = 5.0;  // seconds
constexpr int kRippleSize = 256;

float wrapped(double metres, double size) { return static_cast<float>(metres - std::floor(metres / size) * size); }

}  // namespace

WaterDrawing::~WaterDrawing() {
    for (const gpu::Pipeline p : pipelines_)
        if (p) device_.destroy(p);
    if (copy_pipeline_) device_.destroy(copy_pipeline_);
    if (ripples_) device_.destroy(ripples_);
    if (sampler_) device_.destroy(sampler_);
}

Result<void> WaterDrawing::init(const gpu::BindGroupLayout& light) {
    using B = BindingType;
    const auto binding = [](B type, std::uint32_t slot) {
        return gpu::Binding{.type = type, .slot = slot, .count = 1};
    };
    Result<gpu::PipelineLayout> layout = device_.create_pipeline_layout(
        {.groups = {{{binding(B::ConstantBuffer, 0), binding(B::ConstantBuffer, 1), binding(B::ConstantBuffer, 2)}},
                    {{binding(B::Texture, 0), binding(B::Texture, 1), binding(B::Texture, 2), binding(B::Sampler, 0)}},
                    light},
         .name = "water"});
    if (!layout) return Error{layout.error()};
    layout_ = layout.value();
    layout =
        device_.create_pipeline_layout({.groups = {{{binding(B::Texture, 0), binding(B::Texture, 1),
                                                     binding(B::StorageTexture, 0), binding(B::StorageTexture, 1)}}},
                                        .name = "below the water"});
    if (!layout) return Error{layout.error()};
    copy_layout_ = layout.value();
    Result<gpu::Pipeline> copy = device_.create_compute_pipeline(
        {.layout = copy_layout_, .shader = shaders::below_water::copyMain, .name = "below the water"});
    if (!copy) return Error{copy.error()};
    copy_pipeline_ = copy.value();
    return {};
}

Result<gpu::Pipeline> WaterDrawing::pipeline(bool motion) {
    gpu::Pipeline& known = pipelines_[motion ? 1 : 0];
    if (known) return known;
    namespace code = shaders::water;
    gpu::GraphicsPipelineDesc desc;
    desc.layout = layout_;
    desc.shaders = {code::waterVertex, motion ? code::waterMotionFragment : code::waterFragment};
    desc.cull = gpu::Cull::None;
    desc.colors = {{.format = Format::RGBA16Float}};
    if (motion) desc.colors.push_back({.format = Format::RG16Float});
    desc.depth.format = Format::Depth32Float;
    desc.name = "water";
    Result<gpu::Pipeline> made = device_.create_graphics_pipeline(desc);
    if (made) known = made.value();
    return made;
}

// Slope, height and foam of small waves, as a picture that repeats: a sum of waves with whole numbers of turns.
Result<void> WaterDrawing::make_ripples() {
    if (ripples_) return {};
    constexpr int n = kRippleSize;
    std::uint32_t state = 0x2545F491u;
    const auto random = [&] {  // 0 to 1
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return static_cast<float>(state >> 8) / 16777216.0f;
    };
    // One row of sines for each wave, instead of a sine for each pixel.
    std::vector<float> height(n * n), slope_x(n * n), slope_y(n * n), foam(n * n);
    std::vector<float> sines(n), cosines(n);
    for (int i = 0; i < n; ++i) {
        const float a = 2.0f * kPi * static_cast<float>(i) / static_cast<float>(n);
        sines[static_cast<std::size_t>(i)] = std::sin(a);
        cosines[static_cast<std::size_t>(i)] = std::cos(a);
    }
    float steepest = 0, highest = 0;
    for (int w = 0; w < 56; ++w) {
        const float turns = 2.0f + 26.0f * random() * random();
        const float angle = 2.0f * kPi * random();
        const int kx = static_cast<int>(std::lround(turns * std::cos(angle)));
        const int ky = static_cast<int>(std::lround(turns * std::sin(angle)));
        const float number = std::sqrt(static_cast<float>(kx * kx + ky * ky));
        if (number < 1.0f) continue;
        const float size = 1.0f / (number * std::sqrt(number));
        const int start = static_cast<int>(random() * static_cast<float>(n));
        for (int y = 0; y < n; ++y) {
            for (int x = 0; x < n; ++x) {
                const auto at = static_cast<std::size_t>(((kx * x + ky * y + start) % n + n) % n);
                const auto i = static_cast<std::size_t>(y * n + x);
                height[i] += size * cosines[at];
                slope_x[i] -= size * static_cast<float>(kx) * sines[at];
                slope_y[i] -= size * static_cast<float>(ky) * sines[at];
            }
        }
    }
    for (std::size_t i = 0; i < height.size(); ++i) {
        steepest = std::max({steepest, std::abs(slope_x[i]), std::abs(slope_y[i])});
        highest = std::max(highest, std::abs(height[i]));
    }
    // Foam: the walls between bubbles of many sizes, from the distance to scattered points.
    struct Point {
        float x, y;
    };
    std::vector<Point> points(420);
    for (Point& p : points)
        p = {random() * static_cast<float>(n), random() * static_cast<float>(n)};
    constexpr int kCells = 16;
    std::array<std::vector<Point>, kCells * kCells> cells;
    const auto cell = [&](float v) { return static_cast<int>(v) * kCells / n; };
    for (const Point& p : points)
        cells[static_cast<std::size_t>(cell(p.y) * kCells + cell(p.x))].push_back(p);
    for (int y = 0; y < n; ++y) {
        for (int x = 0; x < n; ++x) {
            float first = 1e9f, second = 1e9f;
            for (int cy = -2; cy <= 2; ++cy) {
                for (int cx = -2; cx <= 2; ++cx) {
                    const int gx = (cell(static_cast<float>(x)) + cx + kCells) % kCells;
                    const int gy = (cell(static_cast<float>(y)) + cy + kCells) % kCells;
                    for (const Point& p : cells[static_cast<std::size_t>(gy * kCells + gx)]) {
                        const auto apart = [](float d) {
                            return std::min(std::abs(d), static_cast<float>(n) - std::abs(d));
                        };
                        const float dx = apart(p.x - static_cast<float>(x)), dy = apart(p.y - static_cast<float>(y));
                        const float d = dx * dx + dy * dy;
                        if (d < first) {
                            second = first;
                            first = d;
                        } else {
                            second = std::min(second, d);
                        }
                    }
                }
            }
            const float wall = 1.0f - std::clamp((std::sqrt(second) - std::sqrt(first)) / 5.0f, 0.0f, 1.0f);
            foam[static_cast<std::size_t>(y * n + x)] = wall;
        }
    }
    std::vector<std::vector<std::byte>> levels(1);
    levels[0].resize(static_cast<std::size_t>(n) * n * 4);
    const auto byte = [](float v) {
        return static_cast<std::byte>(static_cast<std::uint8_t>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)));
    };
    for (std::size_t i = 0; i < height.size(); ++i) {
        const float h = 0.5f + 0.5f * height[i] / highest;
        levels[0][i * 4] = byte(0.5f + 0.5f * slope_x[i] / steepest);
        levels[0][i * 4 + 1] = byte(0.5f + 0.5f * slope_y[i] / steepest);
        levels[0][i * 4 + 2] = byte(h);
        levels[0][i * 4 + 3] = byte(foam[i] * (0.35f + 0.9f * h));
    }
    for (int size = n / 2; size >= 1; size /= 2) {
        const std::vector<std::byte>& from = levels.back();
        std::vector<std::byte> to(static_cast<std::size_t>(size) * static_cast<std::size_t>(size) * 4);
        const std::size_t row = static_cast<std::size_t>(size) * 2 * 4;
        for (std::size_t y = 0; y < static_cast<std::size_t>(size); ++y) {
            for (std::size_t x = 0; x < static_cast<std::size_t>(size); ++x) {
                for (std::size_t c = 0; c < 4; ++c) {
                    int sum = 2;
                    for (const std::size_t place : {std::size_t{0}, std::size_t{4}, row, row + 4})
                        sum += std::to_integer<int>(from[y * 2 * row + x * 8 + place + c]);
                    to[(y * static_cast<std::size_t>(size) + x) * 4 + c] = static_cast<std::byte>(sum / 4);
                }
            }
        }
        levels.push_back(std::move(to));
    }
    const std::vector<std::span<const std::byte>> data(levels.begin(), levels.end());
    Result<gpu::Texture> made = device_.create_texture({.format = Format::RGBA8Unorm,
                                                        .width = n,
                                                        .height = n,
                                                        .mips = static_cast<int>(levels.size()),
                                                        .name = "ripples"},
                                                       data);
    if (!made) return Error{made.error()};
    ripples_ = made.value();
    Result<gpu::Sampler> sampler = device_.create_sampler({.anisotropy = 4, .name = "ripples"});
    if (!sampler) return Error{sampler.error()};
    sampler_ = sampler.value();
    return {};
}

void WaterDrawing::step(const Registry& registry, double seconds) {
    ++steps_;
    std::erase_if(rings_, [&](const Ring& r) { return seconds - r.born > kRingLife || r.born > seconds; });
    registry.view<WaterDisturber>().each([&](Entity e, const WaterDisturber& disturber) {
        if (disturber.strength <= 0.0f) return;
        const Vec3 place = world_pose(registry, e).position;
        auto mover = std::ranges::find(movers_, e, &Mover::entity);
        if (mover == movers_.end()) {
            movers_.push_back({.entity = e, .last = place, .time = seconds, .seen = steps_});
            return;
        }
        mover->seen = steps_;
        const float moved = length(place - mover->last);
        const double since = seconds - mover->time;
        if (since < 0.09 || moved < 0.04f) return;
        // A ring every third of its size, or a small one now and then from something that hardly moves.
        if (moved < std::max(disturber.radius, 0.1f) * 0.7f && since < 0.9) return;
        const std::optional<WaterSurface> water = water_at(registry, place, seconds);
        const float speed = moved / static_cast<float>(since);
        mover->last = place;
        mover->time = seconds;
        if (!water || std::abs(water->height - place.y) > disturber.radius + 0.3f) return;
        rings_.push_back({place.x, place.z, seconds, disturber.strength * std::min(speed * 0.35f, 0.8f)});
    });
    std::erase_if(movers_, [&](const Mover& m) { return m.seen != steps_; });
}

void WaterDrawing::collect(const Registry& registry, const ExtractView& view, float alpha, double seconds,
                           int reflections) {
    constexpr std::array<std::uint32_t, 4> kSteps{0, 12, 28, 48};
    surfaces_.clear();
    const Frustum frustum = Frustum::from_matrix(view.view.view_projection());
    const double before = last_seconds_ >= 0 && last_seconds_ <= seconds ? last_seconds_ : seconds;
    const Vec3 camera = view.view.position;
    std::vector<std::pair<float, Constants>> found;
    registry.view<Water>().each([&](Entity e, const Water& water) {
        const Pose pose = interpolated_pose(registry, e, alpha);
        const Vec3 along = rotate(pose.rotation, {1, 0, 0});
        const Vec3 axis = normalize(Vec3{along.x, 0, along.z}, {1, 0, 0});
        const float half_x = std::abs(water.size.x * pose.scale.x) * 0.5f;
        const float half_z = std::abs(water.size.y * pose.scale.z) * 0.5f;
        if (!(half_x > 1e-3f && half_z > 1e-3f)) return;
        const float reach_x = std::abs(axis.x) * half_x + std::abs(axis.z) * half_z;
        const float reach_z = std::abs(axis.z) * half_x + std::abs(axis.x) * half_z;
        Aabb box;
        box.include(pose.position - Vec3{reach_x, water.wave_height + 0.01f, reach_z});
        box.include(pose.position + Vec3{reach_x, water.wave_height + 0.01f, reach_z});
        if (!frustum.intersects(box)) return;

        Constants c;
        c.place = {pose.position.x, pose.position.y, pose.position.z, 0};
        c.axis = {axis.x, axis.z, half_x, half_z};
        const Vec3 color = linear(water.color);
        c.color = {color.x, color.y, color.z, 1.0f / std::max(water.clearness, 0.01f)};
        const WaterWaves now = water_waves(water, seconds), last = water_waves(water, before);
        for (std::size_t i = 0; i < WaterWaves::kCount; ++i) {
            c.waves[i] = {now.waves[i].x, now.waves[i].z, now.waves[i].phase, now.waves[i].height};
            c.waves_before[i] = {last.waves[i].x, last.waves[i].z, last.waves[i].phase, last.waves[i].height};
        }
        // The pictures repeat, so the way they have moved stays small. 1 / 0.37 and so on: metres of one repeat.
        const double fx = static_cast<double>(water.flow.x), fz = static_cast<double>(water.flow.y);
        const auto away = [&](double x, double z, double scale) {
            return std::pair{wrapped(-(fx + x) * seconds, 1.0 / scale), wrapped(-(fz + z) * seconds, 1.0 / scale)};
        };
        const auto [ax, az] = away(0.11, 0.17, 0.37);
        const auto [bx, bz] = away(-0.13, 0.06, 0.83);
        const auto [cx, cz] = away(0.05, -0.09, 0.061);
        c.drift[0] = {ax, az, -bx, bz};
        c.drift[1] = {cx, cz, 0, 0};
        // Cells for the waves; without them one is enough.
        const auto cells = [&](float half) {
            if (water.wave_height <= 0.0f) return 1.0f;
            return std::clamp(std::ceil(half * 16.0f / std::max(water.wave_length, 0.1f)), 8.0f, 160.0f);
        };
        const Vec3 from = camera - pose.position;
        c.grid = {cells(half_x), cells(half_z),
                  std::clamp(from.x * axis.x + from.z * axis.z, -half_x * 0.999f, half_x * 0.999f),
                  std::clamp(from.z * axis.x - from.x * axis.z, -half_z * 0.999f, half_z * 0.999f)};
        c.ripples = std::clamp(water.ripples, 0.0f, 1.0f);
        c.foam = std::clamp(water.foam, 0.0f, 1.0f);
        c.shore = std::max(water.shore, 0.0f);
        c.refraction = std::clamp(water.refraction, 0.0f, 1.0f);
        c.roughness = std::clamp(water.roughness, 0.0f, 1.0f);
        c.wave_height = std::max(water.wave_height, 0.0f);
        c.longest = water.wave_length;
        c.trace_steps = kSteps[static_cast<std::size_t>(std::clamp(reflections, 0, 3))];
        // The newest rings on this water.
        for (auto r = rings_.rbegin(); r != rings_.rend() && c.ring_count < kRings; ++r) {
            const Vec3 d = Vec3{r->x, 0, r->z} - pose.position;
            if (std::abs(d.x * axis.x + d.z * axis.z) > half_x || std::abs(d.z * axis.x - d.x * axis.z) > half_z)
                continue;
            const double age = seconds - r->born;
            if (age < 0) continue;
            const float left = 1.0f - static_cast<float>(age / kRingLife);
            c.rings[c.ring_count++] = {r->x, r->z, static_cast<float>(age), r->strength * left * left};
        }
        const Vec3 nearest{std::max({box.min.x - camera.x, 0.0f, camera.x - box.max.x}),
                           std::max({box.min.y - camera.y, 0.0f, camera.y - box.max.y}),
                           std::max({box.min.z - camera.z, 0.0f, camera.z - box.max.z})};
        found.emplace_back(length(nearest), c);
    });
    // The closest first: depth is written, so what is behind it costs nothing.
    std::ranges::stable_sort(found, {}, &std::pair<float, Constants>::first);
    for (const auto& [distance, c] : found)
        surfaces_.push_back(c);
    last_seconds_ = seconds;
}

std::uint64_t WaterDrawing::triangles() const {
    std::uint64_t sum = 0;
    for (const Constants& c : surfaces_)
        sum += static_cast<std::uint64_t>(c.grid.x) * static_cast<std::uint64_t>(c.grid.y) * 2;
    return sum;
}

void WaterDrawing::add_passes(RenderGraph& graph, const Inputs& in) {
    if (surfaces_.empty()) return;
    const GraphTexture color_copy = graph.create(
        {.format = Format::RGBA16Float, .width = in.width, .height = in.height, .name = "picture below the water"});
    const GraphTexture depth_copy = graph.create(
        {.format = Format::R32Float, .width = in.width, .height = in.height, .name = "depth below the water"});
    graph.add_pass("below the water")
        .read(in.lit, State::ShaderReadCompute)
        .read(in.depth, State::ShaderReadCompute)
        .write(color_copy, State::ShaderWriteCompute)
        .write(depth_copy, State::ShaderWriteCompute)
        .run([=, this](PassContext& p) {
            const std::array entries{BindGroupEntry::sampled(0, {.texture = p.texture(in.lit)}),
                                     BindGroupEntry::sampled(1, {.texture = p.texture(in.depth)}),
                                     BindGroupEntry::storage(0, gpu::TextureView{.texture = p.texture(color_copy)}),
                                     BindGroupEntry::storage(1, gpu::TextureView{.texture = p.texture(depth_copy)})};
            const Result<gpu::BindGroup> group = device_.transient_bind_group(copy_layout_, 1, entries);
            if (!check(group, "water")) return;
            p.commands.set_pipeline(copy_pipeline_);
            p.commands.bind_group(1, group.value());
            p.commands.dispatch(
                {static_cast<std::uint32_t>((in.width + 7) / 8), static_cast<std::uint32_t>((in.height + 7) / 8), 1});
        });
    auto pass = graph.add_pass("water");
    pass.read(color_copy, State::ShaderReadGraphics)
        .read(depth_copy, State::ShaderReadGraphics)
        .write(in.lit, State::ColorTarget)
        .write(in.depth, State::DepthWrite);
    if (in.motion) pass.write(in.motion, State::ColorTarget);
    for (const GraphTexture t : in.textures)
        pass.read(t, State::ShaderReadGraphics);
    for (const GraphBuffer b : in.buffers)
        pass.read(b, State::ShaderReadGraphics);
    pass.run([=, this](PassContext& p) {
        if (!check(make_ripples(), "water")) return;
        const Result<gpu::Pipeline> pipe = pipeline(static_cast<bool>(in.motion));
        const std::array pictures{BindGroupEntry::sampled(0, {.texture = p.texture(color_copy)}),
                                  BindGroupEntry::sampled(1, {.texture = p.texture(depth_copy)}),
                                  BindGroupEntry::sampled(2, {.texture = ripples_}),
                                  BindGroupEntry::sampling(0, sampler_)};
        const Result<gpu::BindGroup> group = device_.transient_bind_group(layout_, 2, pictures);
        const Result<gpu::BindGroup> light = in.light_group(p, layout_);
        if (!check(pipe, "water") || !check(group, "water") || !check(light, "water")) return;
        gpu::RenderPass targets{.colors = {{.view = p.view(in.lit), .load = gpu::Load::Keep}},
                                .depth = {.view = p.view(in.depth), .load = gpu::Load::Keep}};
        if (in.motion) targets.colors.push_back({.view = p.view(in.motion), .load = gpu::Load::Keep});
        p.commands.begin_rendering(targets);
        p.commands.set_pipeline(pipe.value());
        p.commands.bind_group(2, group.value());
        p.commands.bind_group(3, light.value());
        for (const Constants& c : surfaces_) {
            const Result<gpu::BufferBinding> constants = device_.transient_constants(c);
            if (!check(constants, "water")) break;
            const std::array frame{BindGroupEntry::constants(0, in.frame), BindGroupEntry::constants(1, in.weather),
                                   BindGroupEntry::constants(2, constants.value())};
            const Result<gpu::BindGroup> frame_group = device_.transient_bind_group(layout_, 1, frame);
            if (!check(frame_group, "water")) break;
            p.commands.bind_group(1, frame_group.value());
            p.commands.draw(
                {.vertex_count = static_cast<std::uint32_t>(c.grid.x) * static_cast<std::uint32_t>(c.grid.y) * 6});
        }
        p.commands.end_rendering();
    });
}

}  // namespace maze::scene

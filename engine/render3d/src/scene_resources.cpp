#include "scene_resources.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "maze/core/log.hpp"
#include "texture_levels.hpp"

namespace maze::scene {

float srgb_to_linear(std::uint8_t value) {
    static const std::array<float, 256> table = [] {
        std::array<float, 256> t{};
        for (std::size_t i = 0; i < t.size(); ++i) {
            const float c = static_cast<float>(i) / 255.0f;
            t[i] = c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
        }
        return t;
    }();
    return table[value];
}

namespace {

// Directions as a place on an octahedron, 2 x 16 bits.
std::uint32_t pack_direction(Vec3 n) {
    const float sum = std::abs(n.x) + std::abs(n.y) + std::abs(n.z);
    if (!(sum > 0.0f)) return 0;
    Vec2 p{n.x / sum, n.y / sum};
    if (n.z < 0.0f) {
        p = {(1.0f - std::abs(p.y)) * (p.x >= 0.0f ? 1.0f : -1.0f),
             (1.0f - std::abs(p.x)) * (p.y >= 0.0f ? 1.0f : -1.0f)};
    }
    const auto snorm = [](float v) {
        return static_cast<std::uint32_t>(
            static_cast<std::uint16_t>(static_cast<std::int16_t>(std::lround(std::clamp(v, -1.0f, 1.0f) * 32767.0f))));
    };
    return snorm(p.x) | snorm(p.y) << 16;
}

// Where the pictures of a material go, and the flag that says that they are there.
struct PictureSlot {
    const ImageRef* image;
    std::uint32_t place;
    std::uint32_t flag;
    bool is_color = false;
};
std::vector<PictureSlot> picture_slots(const MaterialData& m) {
    std::vector<PictureSlot> slots;
    if (m.kind == MaterialKind::Ground) {  // see ground.slang
        constexpr std::uint32_t kPlaces[kMaxGroundLayers][3] = {{0, 2, 1}, {5, 6, 7}, {8, 9, 10}, {11, 12, 13}};
        for (std::uint32_t i = 0; i < m.layers.size() && i < kMaxGroundLayers; ++i) {
            const GroundLayer& l = m.layers[i];
            slots.push_back({&l.image, kPlaces[i][0], kLayer << (3 * i), true});
            slots.push_back({&l.normal_image, kPlaces[i][1], kLayer << (3 * i + 1)});
            slots.push_back({&l.packed_image, kPlaces[i][2], kLayer << (3 * i + 2)});
        }
        slots.push_back({&m.mask_image, 3, kMaskMap});
        slots.push_back({&m.emissive_image, 4, kEmissiveMap});
        return slots;
    }
    slots = {{&m.base_color_image, 0, kBaseColorMap, true},
             {&m.metallic_roughness_image, 1, kMetallicRoughnessMap},
             {&m.normal_image, 2, kNormalMap},
             {&m.occlusion_image, 3, kOcclusionMap},
             {&m.emissive_image, 4, kEmissiveMap},
             {&m.detail_normal_image, 5, kDetailNormal},
             {&m.detail_image, 6, kDetail},
             {&m.translucency_image, 7, kTranslucencyMap},
             {&m.height_image, 8, kHeightMap}};
    return slots;
}

template <class T> std::span<const std::byte> bytes_of(const std::vector<T>& v) { return std::as_bytes(std::span(v)); }

}  // namespace

gpu::BindGroupLayout material_layout() {
    gpu::BindGroupLayout layout{{{.type = gpu::BindingType::ConstantBuffer, .slot = 0, .count = 1}}};
    for (std::uint32_t i = 0; i < kMaterialPictures; ++i)
        layout.bindings.push_back({.type = gpu::BindingType::Texture, .slot = i, .count = 1});
    return layout;
}

Resources::~Resources() {
    for (const auto& [key, model] : shapes_)
        destroy(model);
    for (const auto& [key, model] : models_)
        destroy(model);
    for (const auto& [key, pair] : materials_) {
        for (const GpuMaterial& m : pair)
            destroy(m);
    }
    for (const auto& [key, image] : images_) {
        if (image.texture) device_.destroy(image.texture);
    }
    device_.destroy(white_);
    device_.destroy(magenta_);
}

Result<void> Resources::init(gpu::PipelineLayout scene_layout) {
    layout_ = scene_layout;
    const auto one_pixel = [&](std::array<std::uint8_t, 4> color, const char* name) {
        const std::span<const std::byte> data = std::as_bytes(std::span(color));
        return device_.create_texture({.name = name}, std::span(&data, 1));
    };
    const Result<gpu::Texture> white = one_pixel({255, 255, 255, 255}, "white");
    const Result<gpu::Texture> magenta = one_pixel({255, 0, 255, 255}, "missing picture");
    if (!white) return Error{white.error()};
    if (!magenta) return Error{magenta.error()};
    white_ = white.value();
    magenta_ = magenta.value();

    default_ = std::make_shared<MaterialData>();
    missing_ = std::make_shared<MaterialData>();
    return {};
}

bool Resources::may_upload(std::uint64_t bytes) {
    // The first one always fits, however large it is.
    if (!everything_ && uploaded_ > 0 && uploaded_ + bytes > kBytesPerFrame) return false;
    uploaded_ += bytes;
    return true;
}

void Resources::begin_frame(std::uint64_t frame, bool everything) {
    frame_ = frame;
    everything_ = everything;
    uploaded_ = 0;
    std::erase_if(models_, [&](const auto& entry) {
        if (!entry.second.source.expired()) return false;
        destroy(entry.second);
        ++epoch_;
        return true;
    });
    std::erase_if(materials_, [&](const auto& entry) {
        if (std::ranges::any_of(entry.second, [](const GpuMaterial& m) { return m.id != 0 && !m.source.expired(); }))
            return false;
        for (const GpuMaterial& m : entry.second)
            destroy(m);
        ++epoch_;
        return true;
    });
    std::erase_if(images_, [&](const auto& entry) {
        if (!entry.second.source.expired()) return false;
        if (entry.second.texture) device_.destroy(entry.second.texture);
        return true;
    });
}

// --- models ------------------------------------------------------------------------

void Resources::destroy(const GpuModel& model) {
    for (const gpu::Buffer b : {model.positions, model.rest, model.joints, model.indices}) {
        if (b) device_.destroy(b);
    }
}

// Fills buffers and parts; the parts of the meshes follow each other.
Result<void> Resources::upload(GpuModel& model, std::span<const Mesh* const> meshes) {
    std::vector<Vec3> positions;
    std::vector<VertexRest> rest;
    std::vector<VertexJoints> joints;
    std::vector<std::uint32_t> indices;
    const bool any_skin = std::ranges::any_of(meshes, [](const Mesh* mesh) {
        return std::ranges::any_of(mesh->parts, [](const MeshPart& p) { return !p.skin.empty(); });
    });
    for (const Mesh* mesh : meshes) {
        for (const MeshPart& part : mesh->parts) {
            GpuPart& target = model.parts.emplace_back();
            target.id = next_part_++;
            target.vertex_offset = static_cast<std::int32_t>(positions.size());
            target.bounds = part.bounds;
            target.joint_bounds = part.joint_bounds;
            target.skinned = !part.skin.empty();
            target.lods = part.lods;
            for (MeshLod& lod : target.lods)
                lod.first_index += static_cast<std::uint32_t>(indices.size());
            for (const Vertex& v : part.vertices) {
                positions.push_back(v.position);
                VertexRest r;
                r.normal = pack_direction(v.normal);
                r.tangent = (pack_direction(v.tangent.xyz()) & ~1u) | (v.tangent.w > 0.0f ? 1u : 0u);
                r.color = std::uint32_t{v.color.r} | std::uint32_t{v.color.g} << 8 | std::uint32_t{v.color.b} << 16 |
                          std::uint32_t{v.color.a} << 24;
                r.uv[0] = v.uv.x;
                r.uv[1] = v.uv.y;
                r.uv[2] = v.uv2.x;
                r.uv[3] = v.uv2.y;
                rest.push_back(r);
            }
            for (const VertexSkin& s : part.skin) {
                std::array<std::uint32_t, 4> w{};
                for (std::size_t i = 0; i < 4; ++i)
                    w[i] = static_cast<std::uint32_t>(std::lround(std::clamp(s.weights[i], 0.0f, 1.0f) * 65535.0f));
                joints.push_back({{std::uint32_t{s.joints[0]} | std::uint32_t{s.joints[1]} << 16,
                                   std::uint32_t{s.joints[2]} | std::uint32_t{s.joints[3]} << 16, w[0] | w[1] << 16,
                                   w[2] | w[3] << 16}});
            }
            if (any_skin) joints.resize(positions.size());
            indices.insert(indices.end(), part.indices.begin(), part.indices.end());
        }
    }
    if (indices.empty()) return {};
    const auto make = [&](gpu::Buffer& target, gpu::BufferUsage usage, std::span<const std::byte> data,
                          const char* name) -> Result<void> {
        if (data.empty()) return {};
        const Result<gpu::Buffer> buffer =
            device_.create_buffer({.size = data.size(), .usage = usage, .name = name}, data);
        if (!buffer) return Error{buffer.error()};
        target = buffer.value();
        return {};
    };
    if (Result<void> r = make(model.positions, gpu::BufferUsage::Vertex, bytes_of(positions), "positions"); !r)
        return r;
    if (Result<void> r = make(model.rest, gpu::BufferUsage::Vertex, bytes_of(rest), "vertices"); !r) return r;
    if (Result<void> r = make(model.joints, gpu::BufferUsage::Vertex, bytes_of(joints), "joints"); !r) return r;
    return make(model.indices, gpu::BufferUsage::Index, bytes_of(indices), "indices");
}

const GpuModel& Resources::shape(MeshShape shape) {
    const auto [place, added] = shapes_.try_emplace(static_cast<int>(shape));
    GpuModel& model = place->second;
    if (!added) return model;
    const Mesh* mesh = &shape_mesh(shape);
    if (const Result<void> r = upload(model, std::span(&mesh, 1)); !r) {
        log::error("cannot draw a simple shape: {}", r.error());
        model.parts.clear();
    }
    for (std::uint32_t i = 0; i < model.parts.size(); ++i)
        model.draws.push_back({.node = 0, .skin = -1, .material = 0, .part = i});
    model.rest_pose = {Mat4{}};
    return model;
}

const GpuModel* Resources::model(const std::shared_ptr<const ModelData>& data) {
    if (const auto known = models_.find(data.get()); known != models_.end()) return &known->second;
    std::uint64_t bytes = 0;
    for (const Mesh& mesh : data->meshes) {
        for (const MeshPart& part : mesh.parts) {
            bytes += part.vertices.size() * (sizeof(Vec3) + sizeof(VertexRest)) +
                     part.skin.size() * sizeof(VertexJoints) + part.indices.size() * sizeof(std::uint32_t);
        }
    }
    if (!may_upload(bytes)) return nullptr;
    GpuModel& model = models_[data.get()];
    model.source = data;
    std::vector<const Mesh*> meshes;
    std::vector<std::uint32_t> first_part;
    std::uint32_t parts = 0;
    for (const Mesh& mesh : data->meshes) {
        meshes.push_back(&mesh);
        first_part.push_back(parts);
        parts += static_cast<std::uint32_t>(mesh.parts.size());
    }
    if (const Result<void> r = upload(model, meshes); !r) {
        log::error("cannot draw a model: {}", r.error());
        model.error = r.error();
        return &model;
    }
    for (const Skin& skin : data->skins) {
        model.skin_offset.push_back(model.joint_count);
        model.joint_count += static_cast<std::uint32_t>(skin.joints.size());
    }
    for (std::size_t n = 0; n < data->nodes.size(); ++n) {
        const ModelNode& node = data->nodes[n];
        if (node.mesh < 0) continue;
        const auto mesh = static_cast<std::size_t>(node.mesh);
        for (std::size_t p = 0; p < data->meshes[mesh].parts.size(); ++p) {
            const std::uint32_t part = first_part[mesh] + static_cast<std::uint32_t>(p);
            GpuModel::Draw draw{.node = static_cast<int>(n),
                                .skin = model.parts[part].skinned ? node.skin : -1,
                                .material = data->meshes[mesh].parts[p].material,
                                .part = part};
            if (node.instances.empty()) model.draws.push_back(draw);
            for (std::size_t i = 0; i < node.instances.size(); ++i) {
                draw.place = static_cast<int>(model.places.size() + i);
                model.draws.push_back(draw);
            }
        }
        model.places.insert(model.places.end(), node.instances.begin(), node.instances.end());
    }
    std::vector<Pose> local;
    for (const ModelNode& node : data->nodes)
        local.push_back(node.local);
    model.rest_pose = node_matrices(*data, local);
    return &model;
}

// --- images ------------------------------------------------------------------------

Resources::Upload Resources::image(const std::shared_ptr<const ImageData>& data, gpu::Texture& texture) {
    if (!data) return Upload::Failed;
    if (const auto known = images_.find(data.get()); known != images_.end()) {
        texture = known->second.texture;
        return texture ? Upload::Done : Upload::Failed;
    }
    // Without an ImagePrepare the levels are made here.
    const PreparedImage* image = data->prepared.get();
    if (!may_upload(image ? image->levels[0].size() : data->pixels.size())) return Upload::Later;
    std::optional<PreparedImage> made;
    if (!image) image = &made.emplace(make_levels(*data));
    const std::vector<std::span<const std::byte>> levels(image->levels.begin(), image->levels.end());
    const bool srgb = data->usage == ImageUsage::Color;
    gpu::TextureDesc desc{
        .width = image->width, .height = image->height, .mips = static_cast<int>(levels.size()), .name = "picture"};
    switch (image->encoding) {
    case ImageEncoding::Rgba8: desc.format = srgb ? gpu::Format::RGBA8Srgb : gpu::Format::RGBA8Unorm; break;
    case ImageEncoding::RgbaHalf: desc.format = gpu::Format::RGBA16Float; break;
    case ImageEncoding::Bc7: desc.format = srgb ? gpu::Format::BC7Srgb : gpu::Format::BC7Unorm; break;
    case ImageEncoding::Bc5: desc.format = gpu::Format::BC5Unorm; break;
    }
    GpuImage& entry = images_[data.get()];
    entry.source = data;
    const Result<gpu::Texture> created = device_.create_texture(desc, levels);
    if (!created) {
        log::error("cannot use a picture: {}", created.error());
        return Upload::Failed;
    }
    texture = entry.texture = created.value();
    return Upload::Done;
}

// --- materials ---------------------------------------------------------------------

void Resources::destroy(const GpuMaterial& material) {
    if (material.group) device_.destroy(material.group);
    if (material.constants) device_.destroy(material.constants);
}

const GpuMaterial* Resources::material(const std::shared_ptr<const MaterialData>& data, bool fade) {
    std::array<GpuMaterial, 2>& pair = materials_[data.get()];
    GpuMaterial& m = pair[fade ? 1 : 0];
    if (m.checked == frame_ && m.id != 0) return m.ready ? &m : nullptr;
    m.checked = frame_;
    const std::vector<PictureSlot> refs = picture_slots(*data);
    std::vector<const ImageData*> images(refs.size());
    std::vector<bool> failed(refs.size());
    bool loading = false;
    for (std::size_t i = 0; i < refs.size(); ++i) {
        images[i] = refs[i].image->get();
        if (images[i] || refs[i].image->empty()) continue;
        failed[i] = refs[i].image->handle.state() == AssetState::Failed;
        loading |= !failed[i];
    }
    if (m.id != 0 && m.ready && (loading || (images == m.images && failed == m.failed))) return &m;
    if (m.id == 0) {
        m.id = next_material_++;
        m.source = data;
    }
    if (loading) return nullptr;
    // All pictures must be there before anything is made; some may have to wait for the next frame.
    for (const PictureSlot& slot : refs) {
        if (slot.image->empty()) continue;
        gpu::Texture ignored;
        if (image(slot.image->embedded ? slot.image->embedded : slot.image->handle.share(), ignored) == Upload::Later)
            return m.ready ? &m : nullptr;
    }
    if (m.group) ++epoch_;
    destroy(m);
    m.id = next_material_++;  // it looks different now
    m.fade = fade;
    m.group = {};
    m.constants = {};
    m.images = std::move(images);
    m.failed = std::move(failed);
    rebuild(m, *data, fade);
    return m.ready ? &m : nullptr;
}

void Resources::refresh(const GpuMaterial& m) {
    const bool fade = m.fade;
    if (const std::shared_ptr<const MaterialData> data = m.source.lock()) material(data, fade);
}

void Resources::rebuild(GpuMaterial& m, const MaterialData& data, bool fade) {
    MaterialConstants c;
    c.base_color = data.base_color;
    c.emissive = data.emissive;
    c.alpha_cutoff = data.alpha_cutoff;
    c.metallic = data.metallic;
    c.roughness = data.roughness;
    c.normal_scale = data.normal_scale;
    c.occlusion_strength = data.occlusion_strength;
    // The same as transform_uv.
    const float angle = to_radians(data.uv_rotation), cosine = std::cos(angle), sine = std::sin(angle);
    c.uv_x = {cosine * data.uv_scale.x, sine * data.uv_scale.y, data.uv_offset.x, 0};
    c.uv_y = {-sine * data.uv_scale.x, cosine * data.uv_scale.y, data.uv_offset.y, 0};

    c.kind = static_cast<std::uint32_t>(data.kind);
    c.scatter = {data.scatter_color.x, data.scatter_color.y, data.scatter_color.z, data.scatter};
    c.sheen = {data.sheen_color.x, data.sheen_color.y, data.sheen_color.z, data.sheen_roughness};
    c.detail = {data.detail_uv_scale.x, data.detail_uv_scale.y, data.detail_normal_scale, data.translucency};
    c.iris = {data.iris_center.x, data.iris_center.y, data.iris_radius, data.iris_depth};
    c.iris_rim = data.iris_rim;
    c.pupil = data.pupil;
    c.strand_shift = data.strand_shift;
    c.normal_up = data.normal_up;
    c.clear_coat = data.clear_coat;
    c.clear_coat_roughness = data.clear_coat_roughness;
    c.height_scale = data.height_scale;
    c.porosity = data.porosity;
    c.puddles = data.puddles;
    c.layer_sharpness = data.layer_sharpness;
    c.layer_variation = data.layer_variation;
    c.layer_count = static_cast<std::uint32_t>(data.layers.size());
    for (std::size_t i = 0; i < data.layers.size() && i < kMaxGroundLayers; ++i) {
        const GroundLayer& l = data.layers[i];
        c.layers[i].color = {l.color.x, l.color.y, l.color.z, l.roughness};
        c.layers[i].shape = {l.uv_scale.x, l.uv_scale.y, l.normal_scale, 0};
    }
    c.wind = static_cast<std::uint32_t>(data.wind);
    c.wind_data = static_cast<std::uint32_t>(data.wind_data);
    c.wind_strength = data.wind_strength;
    c.wind_height = data.wind_height;

    m.mask = data.alpha_mode == AlphaMode::Mask || data.alpha_mode == AlphaMode::Hashed;
    m.blend = data.alpha_mode == AlphaMode::Blend || fade;
    m.double_sided = data.double_sided;
    m.ground = data.kind == MaterialKind::Ground;
    m.rich = data.rich() && !m.ground;
    m.wind = data.wind != WindKind::None;
    m.full_mesh = data.wind == WindKind::Cloth;
    // A tree moves its leaves by some decimetres; everything else can lie down flat.
    m.reach = data.wind == WindKind::None   ? 0.0f
              : data.wind == WindKind::Tree ? 0.3f + 0.12f * std::abs(data.wind_height)
                                            : std::abs(data.wind_height);
    if (&data == missing_.get()) c.flags |= kMissing;
    if (m.mask) c.flags |= kMask;
    if (m.blend) c.flags |= kBlend;
    if (data.alpha_mode == AlphaMode::Hashed) c.flags |= kHashed;
    if (data.alpha_mode == AlphaMode::Mask && data.kind == MaterialKind::Foliage) c.flags |= kLeaves;
    if (data.strands_along_u) c.flags |= kStrandsAlongU;
    if (data.layers_from_color && m.ground) c.flags |= kWeightsFromColor;
    if (data.wind_data != WindData::Height) c.flags |= kOwnOpacity;
    if (data.wind_data == WindData::Color) c.flags |= kOwnColor;

    std::vector<gpu::BindGroupEntry> entries;
    for (std::uint32_t i = 0; i < kMaterialPictures; ++i)
        entries.push_back(gpu::BindGroupEntry::sampled(i, {.texture = white_}));
    for (const PictureSlot& slot : picture_slots(data)) {
        if (slot.image->empty()) continue;
        const std::shared_ptr<const ImageData> image =
            slot.image->embedded ? slot.image->embedded : slot.image->handle.share();
        gpu::Texture found;
        if (this->image(image, found) == Upload::Done) {
            entries[slot.place] = gpu::BindGroupEntry::sampled(slot.place, {.texture = found});
            c.flags |= slot.flag;
            if (image->filter == ImageFilter::Nearest) c.samplers |= 1u << (slot.place * 2);
            if (image->wrap == ImageWrap::Clamp) c.samplers |= 2u << (slot.place * 2);
            if (slot.image->uv_set == 1) c.uv_sets |= 1u << slot.place;
        } else if (slot.is_color) {  // a missing colour must be seen; the others are left out
            entries[slot.place] = gpu::BindGroupEntry::sampled(slot.place, {.texture = magenta_});
            c.flags |= slot.flag;
        }
    }
    const auto failed = [](const std::string& error) { log::error("cannot use a material: {}", error); };
    const Result<gpu::Buffer> constants = device_.create_buffer(
        {.size = sizeof(c), .usage = gpu::BufferUsage::Constant, .name = "material"}, std::as_bytes(std::span(&c, 1)));
    m.ready = false;
    if (!constants) return failed(constants.error());
    m.constants = constants.value();
    entries.push_back(gpu::BindGroupEntry::constants(0, {.buffer = m.constants}));
    const Result<gpu::BindGroup> group = device_.create_bind_group(layout_, 2, entries);
    if (!group) return failed(group.error());
    m.group = group.value();
    m.ready = true;
}

}  // namespace maze::scene

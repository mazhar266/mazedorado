// From the structure of a glTF file to ModelData.
#include <algorithm>
#include <cmath>
#include <cstring>
#include <exception>
#include <format>
#include <limits>
#include <new>
#include <numeric>
#include <optional>
#include <set>
#include <tuple>

#include "gltf_file.hpp"
#include "maze/core/log.hpp"
#include "maze/model/model.hpp"
#include "mesh_builder.hpp"
#include "prepare.hpp"

namespace maze {
namespace {

constexpr float kMaxPosition = 1e9f;  // metres; far beyond what 32 bit numbers can place well
constexpr float kMaxUv = 1e6f;

struct Options {
    float scale = 1.0f;
    Vec3 rotation;
    bool simplify = true;
    std::map<std::string, std::vector<AnimationEvent>> events;  // by animation
};

std::vector<AnimationEvent> read_events(const std::string& animation, const Json& list) {
    const std::string where = "option \"events\", animation '" + animation + "': ";
    if (!list.is_array()) throw ModelError(where + "expected a list of { \"time\": seconds, \"name\": text }");
    std::vector<AnimationEvent> events;
    for (const Json& item : list) {
        if (!item.is_object()) throw ModelError(where + "expected { \"time\": seconds, \"name\": text }");
        for (const auto& [key, value] : item.items())
            if (key != "time" && key != "name") throw ModelError(where + "unknown key '" + key + "'");
        const auto time = item.find("time"), name = item.find("name");
        if (time == item.end() || !time->is_number() || !(time->get<double>() >= 0.0))
            throw ModelError(where + "\"time\" must be a number of at least 0");
        if (name == item.end() || !name->is_string() || name->get_ref<const std::string&>().empty())
            throw ModelError(where + "\"name\" must be a text that is not empty");
        events.push_back({time->get<float>(), name->get<std::string>(), 0});
    }
    std::stable_sort(events.begin(), events.end(),
                     [](const AnimationEvent& a, const AnimationEvent& b) { return a.time < b.time; });
    std::map<std::string_view, int> seen;
    for (AnimationEvent& event : events)
        event.number = seen[event.name]++;
    return events;
}

Options read_options(const Json& json) {
    Options options;
    if (!json.is_object()) return options;
    for (const auto& [key, value] : json.items()) {
        if (key == "scale") {
            const double v = value.is_number() ? value.get<double>() : 0.0;
            if (!(v >= 1e-6 && v <= 1e6)) throw ModelError("option \"scale\" must be a number more than 0");
            options.scale = static_cast<float>(v);
        } else if (key == "rotation") {
            const bool valid = value.is_array() && value.size() == 3 &&
                               std::all_of(value.begin(), value.end(), [](const Json& n) { return n.is_number(); });
            if (!valid) throw ModelError("option \"rotation\" must be three angles, [x, y, z]");
            options.rotation = value.get<Vec3>();
        } else if (key == "simplify") {
            if (!value.is_boolean()) throw ModelError("option \"simplify\" must be true or false");
            options.simplify = value.get<bool>();
        } else if (key == "events") {
            if (!value.is_object()) throw ModelError("option \"events\" must be an object with names of animations");
            for (const auto& [animation, list] : value.items())
                options.events.emplace(animation, read_events(animation, list));
        } else {
            throw ModelError("unknown model option '" + key + "'");
        }
    }
    return options;
}

float limited(float value, float min, float max, float fallback) {
    return std::isfinite(value) ? std::clamp(value, min, max) : fallback;
}
Vec3 to_vec3(const std::array<float, 16>& v) { return {v[0], v[1], v[2]}; }
bool usable(Vec3 v, float limit) { return std::abs(v.x) <= limit && std::abs(v.y) <= limit && std::abs(v.z) <= limit; }

// cgltf copies some numbers from the file without a look at them, and an enum may not hold any number.
template <class E> bool holds(const E& field, E value) {
    static_assert(sizeof(E) == sizeof(int));
    int number = 0;
    std::memcpy(&number, &field, sizeof number);
    return number == static_cast<int>(value);
}

std::uint8_t to_byte(float v) { return static_cast<std::uint8_t>(limited(v, 0.0f, 1.0f, 1.0f) * 255.0f + 0.5f); }

class Importer {
public:
    Importer(const AssetSource& source, const ImagePrepare& prepare)
        : options_(read_options(source.info.options)), file_(source), gltf_(file_.data()), prepare_(prepare) {}

    ModelData run() {
        root_ = {{}, Quat::from_euler(options_.rotation), {options_.scale, options_.scale, options_.scale}};
        note_ignored_extensions();
        order_nodes();
        materials();
        skins();
        meshes();
        nodes();
        animations();
        bounds();
        return std::move(model_);
    }
    const std::set<std::string>& ignored() const { return ignored_; }

private:
    // --- Nodes ---

    void note_ignored_extensions() {
        for (std::size_t i = 0; i < gltf_.extensions_used_count; ++i) {
            const std::string name = GltfFile::text(gltf_.extensions_used[i]);
            if (!GltfFile::supports(name)) ignored_.insert(name);
        }
        if (gltf_.cameras_count > 0) ignored_.insert("cameras");
    }

    std::size_t index(const cgltf_node* node) const { return static_cast<std::size_t>(node - gltf_.nodes); }

    // Parents before children, otherwise in the order of the file. Takes the nodes of the scene that the file shows
    // first, and what the skins in it need.
    void order_nodes() {
        const std::size_t count = gltf_.nodes_count;
        node_index_.assign(count, -1);
        const cgltf_scene* scene = gltf_.scene ? gltf_.scene : (gltf_.scenes_count > 0 ? gltf_.scenes : nullptr);
        if (scene) {
            for (std::size_t i = 0; i < scene->nodes_count; ++i)
                add_tree(*scene->nodes[i]);
        } else {
            for (std::size_t i = 0; i < count; ++i)
                if (!gltf_.nodes[i].parent) add_tree(gltf_.nodes[i]);
            if (count > 0 && order_.empty()) throw ModelError("a node is its own parent");
        }
        std::set<const cgltf_skin*> seen;
        for (std::size_t i = 0; i < order_.size(); ++i) {  // grows in the loop
            const cgltf_skin* skin = order_[i]->skin;
            if (!skin || !seen.insert(skin).second) continue;
            for (std::size_t j = 0; j < skin->joints_count; ++j) {
                if (node_index_[index(skin->joints[j])] >= 0) continue;
                const cgltf_node* top = skin->joints[j];
                for (std::size_t steps = 0; top->parent; top = top->parent)
                    if (++steps > count) throw ModelError("a node is its own parent");
                add_tree(*top);
            }
        }
    }

    void add_tree(const cgltf_node& top) {
        std::vector<const cgltf_node*> open{&top};
        while (!open.empty()) {
            const cgltf_node* node = open.back();
            open.pop_back();
            int& place = node_index_[index(node)];
            if (place >= 0) continue;  // listed twice
            place = static_cast<int>(order_.size());
            order_.push_back(node);
            for (std::size_t i = node->children_count; i-- > 0;)
                open.push_back(node->children[i]);
        }
    }

    void nodes() {
        for (const cgltf_node* node : order_) {
            ModelNode out;
            out.name = GltfFile::text(node->name);
            // cgltf makes sure that each node has one parent. A parent outside comes from a scene that names a child.
            if (node->parent) out.parent = node_index_[index(node->parent)];
            if (node->has_matrix) {
                Mat4 matrix;
                std::copy(std::begin(node->matrix), std::end(node->matrix), matrix.m.begin());
                out.local = pose_from_matrix(matrix);
            } else {
                if (node->has_translation)
                    out.local.position = {node->translation[0], node->translation[1], node->translation[2]};
                if (node->has_rotation)
                    out.local.rotation =
                        normalize(Quat{node->rotation[0], node->rotation[1], node->rotation[2], node->rotation[3]});
                if (node->has_scale) out.local.scale = {node->scale[0], node->scale[1], node->scale[2]};
            }
            if (!usable(out.local.position, kMaxPosition) || !usable(out.local.scale, kMaxPosition))
                throw ModelError("node '" + out.name + "' has a transform that is too large");
            if (out.parent < 0) out.local = combine(root_, out.local);
            if (node->mesh) {
                out.mesh = static_cast<int>(node->mesh - gltf_.meshes);
                if (node->skin) set_skin(out, static_cast<int>(node->skin - gltf_.skins));
            }
            if (node->has_mesh_gpu_instancing && node->mesh) read_instances(out, node->mesh_gpu_instancing);
            if (node->light) ignored_.insert("lights");
            model_.nodes.push_back(std::move(out));
        }
    }

    void read_instances(ModelNode& node, const cgltf_mesh_gpu_instancing& in) {
        if (node.skin >= 0) throw ModelError("node '" + node.name + "' has a skin and instances");
        std::size_t count = 0;
        std::optional<Accessor> position, rotation, scale;
        for (std::size_t i = 0; i < in.attributes_count; ++i) {
            const std::string name = GltfFile::text(in.attributes[i].name);
            std::optional<Accessor>* target = name == "TRANSLATION" ? &position
                                              : name == "ROTATION"  ? &rotation
                                              : name == "SCALE"     ? &scale
                                                                    : nullptr;
            if (!target) continue;  // numbers for a program of its own
            target->emplace(file_, *in.attributes[i].data, name);
            (*target)->require({name == "ROTATION" ? cgltf_type_vec4 : cgltf_type_vec3});
            if (count != 0 && (*target)->count() != count)
                throw ModelError("the instances of node '" + node.name + "' have lists of different lengths");
            count = (*target)->count();
        }
        file_.budget().charge(count, sizeof(Mat4));
        for (std::size_t i = 0; i < count; ++i) {
            Pose pose;
            if (position) pose.position = to_vec3(position->read(i));
            if (rotation) {
                const std::array<float, 16> q = rotation->read(i);
                pose.rotation = normalize(Quat{q[0], q[1], q[2], q[3]});
            }
            if (scale) pose.scale = to_vec3(scale->read(i));
            if (!usable(pose.position, kMaxPosition) || !usable(pose.scale, kMaxPosition))
                throw ModelError("an instance of node '" + node.name + "' has a transform that is too large");
            node.instances.push_back(pose.matrix());
        }
    }

    void set_skin(ModelNode& node, int skin) {
        const std::size_t joints = model_.skins[static_cast<std::size_t>(skin)].joints.size();
        for (const MeshPart& part : model_.meshes[static_cast<std::size_t>(node.mesh)].parts)
            if (part.joint_bounds.size() > joints)
                throw ModelError("a vertex of node '" + node.name + "' uses a joint that its skin does not have");
        node.skin = skin;
    }

    // --- Materials ---

    ImageRef image(const cgltf_texture_view& view, ImageUsage usage) {
        ImageRef ref;
        if (!view.texture) return ref;
        const cgltf_texture& texture = *view.texture;
        if (!texture.image) {
            ignored_.insert(texture.has_webp || texture.has_basisu ? "images that are not PNG or JPG"
                                                                   : "textures without an image");
            return ref;
        }
        const int set = view.has_transform && view.transform.has_texcoord ? view.transform.texcoord : view.texcoord;
        if (set == 0 || set == 1)
            ref.uv_set = set;
        else
            ignored_.insert("UV sets after the second");

        ImageFilter filter = ImageFilter::Linear;
        ImageWrap wrap = ImageWrap::Repeat;
        if (const cgltf_sampler* sampler = texture.sampler) {
            const auto both = [sampler](cgltf_wrap_mode mode) {
                return holds(sampler->wrap_s, mode) && holds(sampler->wrap_t, mode);
            };
            if (holds(sampler->mag_filter, cgltf_filter_type_nearest)) filter = ImageFilter::Nearest;
            if (both(cgltf_wrap_mode_clamp_to_edge))
                wrap = ImageWrap::Clamp;
            else if (!both(cgltf_wrap_mode_repeat))
                ignored_.insert("wrap modes other than repeat, or clamp in both directions");
        }
        auto& shared = images_[{texture.image, usage, filter, wrap}];
        if (!shared) shared = decode(*texture.image, usage, filter, wrap);
        ref.embedded = shared;
        return ref;
    }

    std::shared_ptr<const ImageData> decode(const cgltf_image& image, ImageUsage usage, ImageFilter filter,
                                            ImageWrap wrap) {
        const std::string name = GltfFile::text(image.name ? image.name : "");
        std::span<const std::byte> bytes;
        if (image.buffer_view)
            bytes = file_.view(*image.buffer_view);
        else if (image.uri)
            bytes = file_.read_uri(GltfFile::text(image.uri));
        else
            throw ModelError("image '" + name + "' has no data");
        Result<ImageData> decoded = decode_image_data(bytes, usage);
        if (!decoded) throw ModelError("image '" + name + "': " + decoded.error());
        // Pictures have a limit of their own, because they pack much better than meshes.
        image_bytes_ += decoded.value().pixels.size();
        if (image_bytes_ > (std::uint64_t{256} << 20) + file_.input_bytes() * 4400)
            throw ModelError("the pictures would need far more memory than the size of the file allows");
        auto result = std::make_shared<ImageData>(std::move(decoded).value());
        result->filter = filter;
        result->wrap = wrap;
        if (const Result<void> prepared = prepare_image(*result, prepare_); !prepared)
            throw ModelError("image '" + name + "': " + prepared.error());
        return result;
    }

    void materials() {
        for (std::size_t i = 0; i < gltf_.materials_count; ++i) {
            const cgltf_material& in = gltf_.materials[i];
            const cgltf_pbr_metallic_roughness& pbr = in.pbr_metallic_roughness;
            MaterialData out;
            const auto factor = [](float v) { return limited(v, 0.0f, 1.0f, 1.0f); };
            out.base_color = {factor(pbr.base_color_factor[0]), factor(pbr.base_color_factor[1]),
                              factor(pbr.base_color_factor[2]), factor(pbr.base_color_factor[3])};
            out.metallic = factor(pbr.metallic_factor);
            out.roughness = factor(pbr.roughness_factor);
            const float strength =
                in.has_emissive_strength ? limited(in.emissive_strength.emissive_strength, 0.0f, 1e9f, 1.0f) : 1.0f;
            out.emissive =
                Vec3{factor(in.emissive_factor[0]), factor(in.emissive_factor[1]), factor(in.emissive_factor[2])} *
                strength;
            out.base_color_image = image(pbr.base_color_texture, ImageUsage::Color);
            out.metallic_roughness_image = image(pbr.metallic_roughness_texture, ImageUsage::Data);
            out.normal_image = image(in.normal_texture, ImageUsage::Normal);
            out.occlusion_image = image(in.occlusion_texture, ImageUsage::Data);
            out.emissive_image = image(in.emissive_texture, ImageUsage::Color);
            // cgltf sets 1 where a texture has no value for these.
            if (in.normal_texture.texture) out.normal_scale = limited(in.normal_texture.scale, 0.0f, 1e9f, 1.0f);
            if (in.occlusion_texture.texture) out.occlusion_strength = factor(in.occlusion_texture.scale);
            out.alpha_mode = in.alpha_mode == cgltf_alpha_mode_mask    ? AlphaMode::Mask
                             : in.alpha_mode == cgltf_alpha_mode_blend ? AlphaMode::Blend
                                                                       : AlphaMode::Opaque;
            out.alpha_cutoff = limited(in.alpha_cutoff, 0.0f, 1.0f, 0.5f);
            out.double_sided = in.double_sided != 0;
            uv_transform(in, out);
            model_.materials.push_back(std::move(out));
            model_.material_names.push_back(GltfFile::text(in.name));
        }
    }

    // glTF has a transform per texture, and the engine one per material: that of the first texture that is used.
    void uv_transform(const cgltf_material& in, MaterialData& out) {
        const auto values = [](const cgltf_texture_view& view) {
            const cgltf_texture_transform& t = view.transform;
            const auto number = [](float v, float fallback) { return limited(v, -kMaxUv, kMaxUv, fallback); };
            if (!view.has_transform) return std::array<float, 5>{1, 1, 0, 0, 0};
            return std::array<float, 5>{number(t.scale[0], 1), number(t.scale[1], 1), number(t.offset[0], 0),
                                        number(t.offset[1], 0), number(t.rotation, 0)};
        };
        const std::array<float, 5>* first = nullptr;
        std::array<float, 5> all[5];
        std::size_t count = 0;
        for (const cgltf_texture_view* view :
             {&in.pbr_metallic_roughness.base_color_texture, &in.pbr_metallic_roughness.metallic_roughness_texture,
              &in.normal_texture, &in.occlusion_texture, &in.emissive_texture}) {
            if (!view->texture) continue;
            all[count] = values(*view);
            if (!first) first = all;
            if (all[count++] != *first) ignored_.insert("different UV transforms in one material");
        }
        if (!first) return;
        out.uv_scale = {(*first)[0], (*first)[1]};
        out.uv_offset = {(*first)[2], (*first)[3]};
        out.uv_rotation = std::remainder(to_degrees((*first)[4]), 360.0f);
    }

    // --- Skins ---

    void skins() {
        for (std::size_t i = 0; i < gltf_.skins_count; ++i) {
            const cgltf_skin& in = gltf_.skins[i];
            Skin out;
            out.name = GltfFile::text(in.name);
            if (in.joints_count > std::numeric_limits<std::uint16_t>::max())
                throw ModelError("skin '" + out.name + "' has too many joints");
            max_joints_ = std::max(max_joints_, in.joints_count);
            for (std::size_t j = 0; j < in.joints_count; ++j)
                out.joints.push_back(node_index_[index(in.joints[j])]);
            if (std::find(out.joints.begin(), out.joints.end(), -1) != out.joints.end()) {
                out.joints.clear();  // of a scene that is not shown; no node uses this skin
                model_.skins.push_back(std::move(out));
                continue;
            }
            out.inverse_bind.resize(in.joints_count);
            if (in.inverse_bind_matrices) {
                const Accessor matrices(file_, *in.inverse_bind_matrices, "inverseBindMatrices");
                matrices.require({cgltf_type_mat4});
                if (matrices.count() < in.joints_count)
                    throw ModelError("skin '" + out.name + "' has less matrices than joints");
                for (std::size_t j = 0; j < in.joints_count; ++j) {
                    out.inverse_bind[j].m = matrices.read(j);
                    for (float v : out.inverse_bind[j].m)
                        if (!(std::abs(v) <= kMaxPosition))
                            throw ModelError("skin '" + out.name + "' has a matrix that is too large");
                }
            }
            model_.skins.push_back(std::move(out));
        }
    }

    // --- Meshes ---

    static const cgltf_accessor* find(const cgltf_primitive& primitive, cgltf_attribute_type type, int index) {
        for (std::size_t i = 0; i < primitive.attributes_count; ++i)
            if (primitive.attributes[i].type == type && primitive.attributes[i].index == index)
                return primitive.attributes[i].data;
        return nullptr;
    }

    // At worst, every corner of every triangle becomes a vertex. Looked at for all meshes first, so that a file which
    // repeats its data thousands of times is refused before any work is done.
    void charge_meshes() {
        for (std::size_t i = 0; i < gltf_.meshes_count; ++i) {
            for (std::size_t p = 0; p < gltf_.meshes[i].primitives_count; ++p) {
                const cgltf_primitive& part = gltf_.meshes[i].primitives[p];
                const cgltf_accessor* positions = find(part, cgltf_attribute_type_position, 0);
                if (!positions) continue;
                for (const cgltf_accessor* a : {positions, static_cast<const cgltf_accessor*>(part.indices)})
                    if (a && a->buffer_view) file_.view(*a->buffer_view);  // the limit grows with each file it reads
                const bool skin = find(part, cgltf_attribute_type_joints, 0) != nullptr;
                file_.budget().charge(part.indices ? part.indices->count : positions->count,
                                      sizeof(Vertex) + sizeof(std::uint32_t) * 3 + (skin ? sizeof(VertexSkin) : 0));
            }
        }
    }

    void meshes() {
        charge_meshes();
        for (std::size_t i = 0; i < gltf_.meshes_count; ++i) {
            const cgltf_mesh& in = gltf_.meshes[i];
            Mesh out;
            out.name = GltfFile::text(in.name);
            for (std::size_t p = 0; p < in.primitives_count; ++p) {
                try {
                    add_part(in.primitives[p], out);
                } catch (const ModelError& e) {
                    throw ModelError(std::format("mesh {} '{}': {}", i, out.name, e.what()));
                }
            }
            for (const MeshPart& part : out.parts)
                out.bounds.include(part.bounds);
            model_.meshes.push_back(std::move(out));
        }
    }

    void add_part(const cgltf_primitive& in, Mesh& mesh) {
        if (in.targets_count > 0) ignored_.insert("morph targets");
        if (in.type != cgltf_primitive_type_triangles && in.type != cgltf_primitive_type_triangle_strip &&
            in.type != cgltf_primitive_type_triangle_fan) {
            ignored_.insert("points and lines");
            return;
        }
        const cgltf_accessor* positions = find(in, cgltf_attribute_type_position, 0);
        if (!positions) {  // allowed, but there is nothing to draw
            ignored_.insert("meshes without positions");
            return;
        }
        RawPart raw;
        raw.indices = triangles(in, positions->count);
        if (raw.indices.empty()) return;
        const std::vector<std::uint32_t> used = used_vertices(raw.indices, positions->count);
        read_vertices(in, used, raw);
        read_skin(in, used, raw);

        const int material = in.material ? static_cast<int>(in.material - gltf_.materials) : -1;
        const int uv = material >= 0 ? model_.materials[static_cast<std::size_t>(material)].normal_image.uv_set : 0;
        MeshPart part = build_part(std::move(raw), uv, options_.simplify);
        part.material = material;
        file_.budget().charge(part.joint_bounds.size(), sizeof(Aabb));
        mesh.parts.push_back(std::move(part));
    }

    std::vector<std::uint32_t> triangles(const cgltf_primitive& in, std::size_t vertex_count) {
        std::vector<std::uint32_t> list;
        if (in.indices) {
            const Accessor accessor(file_, *in.indices, "indices");
            accessor.require({cgltf_type_scalar});
            if (!accessor.has_integers()) throw ModelError("indices: wrong type of numbers");
            list.resize(accessor.count());
            for (std::size_t i = 0; i < list.size(); ++i) {
                list[i] = accessor.read_integer(i);
                if (list[i] >= vertex_count) throw ModelError("indices: there is no vertex with this number");
            }
        } else {
            if (vertex_count > std::numeric_limits<std::uint32_t>::max()) throw ModelError("too many vertices");
            list.resize(vertex_count);
            std::iota(list.begin(), list.end(), 0u);
        }

        const bool strip = in.type == cgltf_primitive_type_triangle_strip;
        const bool separate = in.type == cgltf_primitive_type_triangles;
        if (separate && list.size() % 3 != 0) throw ModelError("the number of indices is not a multiple of 3");
        const std::size_t count = separate ? list.size() / 3 : (list.size() < 3 ? 0 : list.size() - 2);
        if (!separate) file_.budget().charge(count, 3 * (sizeof(Vertex) + sizeof(VertexSkin)));
        std::vector<std::uint32_t> out;
        out.reserve(count * 3);
        for (std::size_t i = 0; i < count; ++i) {
            std::uint32_t a = 0, b = 0, c = 0;
            if (separate) {
                a = list[i * 3], b = list[i * 3 + 1], c = list[i * 3 + 2];
            } else if (strip) {
                a = list[i], b = list[i + 1 + i % 2], c = list[i + 2 - i % 2];
            } else {
                a = list[i + 1], b = list[i + 2], c = list[0];
            }
            if (a != b && b != c && a != c) out.insert(out.end(), {a, b, c});
        }
        return out;
    }

    // The sorted list of vertices that the triangles use, which then count from 0. Many parts can share one large list
    // of vertices, so the effort must depend on the triangles alone.
    static std::vector<std::uint32_t> used_vertices(std::vector<std::uint32_t>& indices, std::size_t vertex_count) {
        std::vector<std::uint32_t> used;
        if (vertex_count <= indices.size() * 4) {
            std::vector<std::uint32_t> place(vertex_count, 0);
            for (std::uint32_t i : indices)
                place[i] = 1;
            for (std::uint32_t i = 0; i < vertex_count; ++i) {
                if (place[i] == 0) continue;
                place[i] = static_cast<std::uint32_t>(used.size());
                used.push_back(i);
            }
            for (std::uint32_t& i : indices)
                i = place[i];
            return used;
        }
        used = indices;
        std::sort(used.begin(), used.end());
        used.erase(std::unique(used.begin(), used.end()), used.end());
        for (std::uint32_t& i : indices)
            i = static_cast<std::uint32_t>(std::lower_bound(used.begin(), used.end(), i) - used.begin());
        return used;
    }

    // Calls fn(index of the vertex, values) for each used vertex. False when the attribute is missing.
    template <class F>
    bool attribute(const cgltf_primitive& in, cgltf_attribute_type type, int set, std::string name,
                   std::initializer_list<cgltf_type> types, const std::vector<std::uint32_t>& used, F&& fn) {
        const cgltf_accessor* accessor = find(in, type, set);
        if (!accessor) return false;
        const Accessor values(file_, *accessor, std::move(name));
        values.require(types);
        if (used.back() >= values.count()) throw ModelError("the attributes have different lengths");
        for (std::size_t i = 0; i < used.size(); ++i)
            fn(i, values.read(used[i]));
        return true;
    }

    void read_vertices(const cgltf_primitive& in, const std::vector<std::uint32_t>& used, RawPart& raw) {
        raw.vertices.resize(used.size());
        attribute(in, cgltf_attribute_type_position, 0, "POSITION", {cgltf_type_vec3}, used,
                  [&](std::size_t i, auto v) {
                      raw.vertices[i].position = to_vec3(v);
                      if (!usable(raw.vertices[i].position, kMaxPosition))
                          throw ModelError("POSITION: a number is too large");
                  });
        raw.has_normals = attribute(
            in, cgltf_attribute_type_normal, 0, "NORMAL", {cgltf_type_vec3}, used,
            [&](std::size_t i, auto v) { raw.vertices[i].normal = normalize(to_vec3(v), {0.0f, 1.0f, 0.0f}); });
        raw.has_tangents =
            raw.has_normals && attribute(in, cgltf_attribute_type_tangent, 0, "TANGENT", {cgltf_type_vec4}, used,
                                         [&](std::size_t i, auto v) {
                                             const Vec3 t = normalize(to_vec3(v), {1.0f, 0.0f, 0.0f});
                                             raw.vertices[i].tangent = {t.x, t.y, t.z, v[3] < 0.0f ? -1.0f : 1.0f};
                                         });
        const auto uv = [](const std::array<float, 16>& v) {
            return Vec2{limited(v[0], -kMaxUv, kMaxUv, 0.0f), limited(v[1], -kMaxUv, kMaxUv, 0.0f)};
        };
        raw.has_uv[0] = attribute(in, cgltf_attribute_type_texcoord, 0, "TEXCOORD_0", {cgltf_type_vec2}, used,
                                  [&](std::size_t i, auto v) { raw.vertices[i].uv = uv(v); });
        raw.has_uv[1] = attribute(in, cgltf_attribute_type_texcoord, 1, "TEXCOORD_1", {cgltf_type_vec2}, used,
                                  [&](std::size_t i, auto v) { raw.vertices[i].uv2 = uv(v); });
        const cgltf_accessor* color = find(in, cgltf_attribute_type_color, 0);
        const bool alpha = color && color->type == cgltf_type_vec4;
        attribute(in, cgltf_attribute_type_color, 0, "COLOR_0", {cgltf_type_vec3, cgltf_type_vec4}, used,
                  [&](std::size_t i, auto v) {
                      raw.vertices[i].color = {to_byte(v[0]), to_byte(v[1]), to_byte(v[2]),
                                               alpha ? to_byte(v[3]) : std::uint8_t{255}};
                  });
        if (find(in, cgltf_attribute_type_color, 1)) ignored_.insert("vertex colours after the first set");
    }

    // Up to eight joints per vertex are read, and the four with the largest weights are kept.
    void read_skin(const cgltf_primitive& in, const std::vector<std::uint32_t>& used, RawPart& raw) {
        if (max_joints_ == 0 || !find(in, cgltf_attribute_type_joints, 0) || !find(in, cgltf_attribute_type_weights, 0))
            return;
        struct Influence {
            float weight = 0.0f;
            std::uint16_t joint = 0;
        };
        std::vector<std::array<Influence, 8>> influences(used.size());
        for (int set = 0; set < 2; ++set) {
            const std::size_t first = static_cast<std::size_t>(set) * 4;
            if (!find(in, cgltf_attribute_type_joints, set)) break;
            attribute(in, cgltf_attribute_type_weights, set, "WEIGHTS", {cgltf_type_vec4}, used,
                      [&](std::size_t i, auto v) {
                          for (std::size_t k = 0; k < 4; ++k)
                              influences[i][first + k].weight = limited(v[k], 0.0f, 1.0f, 0.0f);
                      });
            attribute(in, cgltf_attribute_type_joints, set, "JOINTS", {cgltf_type_vec4}, used,
                      [&](std::size_t i, auto v) {
                          for (std::size_t k = 0; k < 4; ++k) {
                              Influence& influence = influences[i][first + k];
                              if (!(influence.weight > 0.0f)) continue;  // then the joint can be any number
                              if (!(v[k] >= 0.0f && v[k] < static_cast<float>(max_joints_)))
                                  throw ModelError("a vertex uses a joint that no skin has");
                              influence.joint = static_cast<std::uint16_t>(v[k]);
                          }
                      });
        }
        raw.skin.resize(used.size());
        for (std::size_t i = 0; i < used.size(); ++i) {
            std::array<Influence, 8>& all = influences[i];
            std::stable_sort(all.begin(), all.end(),
                             [](const Influence& a, const Influence& b) { return a.weight > b.weight; });
            const float sum = all[0].weight + all[1].weight + all[2].weight + all[3].weight;
            if (!(sum > 0.0f)) {
                raw.skin[i].weights[0] = 1.0f;
                continue;
            }
            for (std::size_t k = 0; k < 4; ++k) {
                raw.skin[i].joints[k] = all[k].joint;
                raw.skin[i].weights[k] = all[k].weight / sum;
            }
        }
    }

    // --- Animations ---

    void animations() {
        for (std::size_t i = 0; i < gltf_.animations_count; ++i) {
            const cgltf_animation& in = gltf_.animations[i];
            ModelAnimation out;
            out.name = GltfFile::text(in.name);
            if (out.name.empty()) out.name = std::format("animation_{}", i);
            for (std::size_t c = 0; c < in.channels_count; ++c) {
                try {
                    add_channel(in.channels[c], out);
                } catch (const ModelError& e) {
                    throw ModelError(std::format("animation '{}': {}", out.name, e.what()));
                }
            }
            model_.animations.push_back(std::move(out));
        }
        for (auto& [name, events] : options_.events) {
            const int index = model_.find_animation(name);
            if (index < 0) throw ModelError("option \"events\": the model has no animation '" + name + "'");
            ModelAnimation& animation = model_.animations[static_cast<std::size_t>(index)];
            if (!events.empty() && events.back().time > animation.duration)
                throw ModelError(
                    std::format("option \"events\": '{}' comes at {} seconds, but animation '{}' ends at {}",
                                events.back().name, events.back().time, name, animation.duration));
            animation.events = std::move(events);
        }
    }

    void add_channel(const cgltf_animation_channel& in, ModelAnimation& animation) {
        if (in.target_path == cgltf_animation_path_type_weights) {
            ignored_.insert("morph targets");
            return;
        }
        if (!in.target_node || node_index_[index(in.target_node)] < 0) return;
        AnimationChannel out;
        out.node = node_index_[index(in.target_node)];
        switch (in.target_path) {
        case cgltf_animation_path_type_translation: out.path = ChannelPath::Position; break;
        case cgltf_animation_path_type_rotation: out.path = ChannelPath::Rotation; break;
        case cgltf_animation_path_type_scale: out.path = ChannelPath::Scale; break;
        default: return;  // from an extension
        }
        const bool cubic = in.sampler->interpolation == cgltf_interpolation_type_cubic_spline;
        out.interpolation = cubic                                                        ? Interpolation::Cubic
                            : in.sampler->interpolation == cgltf_interpolation_type_step ? Interpolation::Step
                                                                                         : Interpolation::Linear;
        const Accessor times(file_, *in.sampler->input, "the times");
        const Accessor values(file_, *in.sampler->output, "the values");
        times.require({cgltf_type_scalar});
        values.require({out.path == ChannelPath::Rotation ? cgltf_type_vec4 : cgltf_type_vec3});
        const std::size_t per_key = cubic ? 3 : 1;
        if (times.count() == 0) return;
        if (values.count() / per_key < times.count()) throw ModelError("there are less values than times");
        file_.budget().charge(times.count(), sizeof(float) + sizeof(Vec4) * per_key);

        out.times.resize(times.count());
        for (std::size_t i = 0; i < times.count(); ++i) {
            const float t = times.read(i)[0];
            if (!(t >= 0.0f && t <= 1e6f) || (i > 0 && t < out.times[i - 1]))
                throw ModelError("the times must rise from 0");
            out.times[i] = t;
        }
        out.values.resize(times.count() * per_key);
        for (std::size_t i = 0; i < out.values.size(); ++i) {
            const std::array<float, 16> v = values.read(i);
            for (std::size_t k = 0; k < 4; ++k)
                if (!(std::abs(v[k]) <= kMaxPosition)) throw ModelError("a value is too large");
            const bool tangent = cubic && i % 3 != 1;
            out.values[i] = channel_value(out, {v[0], v[1], v[2], v[3]}, tangent);
        }
        animation.duration = std::max(animation.duration, out.times.back());
        animation.channels.push_back(std::move(out));
    }

    // Nodes without parent contain the options of the manifest, so their animation must do the same.
    Vec4 channel_value(const AnimationChannel& channel, Vec4 v, bool tangent) const {
        const bool top = !order_[static_cast<std::size_t>(channel.node)]->parent;
        if (channel.path == ChannelPath::Rotation) {
            Quat q{v.x, v.y, v.z, v.w};
            if (!tangent) q = normalize(q);
            if (top) q = root_.rotation * q;
            return {q.x, q.y, q.z, q.w};
        }
        Vec3 p = v.xyz();
        if (top)
            p = channel.path == ChannelPath::Scale ? p * options_.scale : rotate(root_.rotation, p * options_.scale);
        return {p.x, p.y, p.z, 0.0f};
    }

    // --- Bounds ---

    void bounds() {
        std::vector<Pose> rest;
        for (const ModelNode& node : model_.nodes)
            rest.push_back(node.local);
        const std::vector<Mat4> matrices = node_matrices(model_, rest);
        std::set<std::pair<int, int>> skinned;  // where a node is does not matter for these: once is enough
        for (std::size_t i = 0; i < model_.nodes.size(); ++i) {
            const ModelNode& node = model_.nodes[i];
            if (node.mesh < 0) continue;
            const Mesh& mesh = model_.meshes[static_cast<std::size_t>(node.mesh)];
            const bool moved_by_joints =
                node.skin >= 0 && std::any_of(mesh.parts.begin(), mesh.parts.end(),
                                              [](const MeshPart& part) { return !part.skin.empty(); });
            if (!moved_by_joints) {
                if (mesh.bounds.empty()) continue;
                if (node.instances.empty()) model_.bounds.include(transform(matrices[i], mesh.bounds));
                for (const Mat4& place : node.instances)
                    model_.bounds.include(transform(matrices[i] * place, mesh.bounds));
                continue;
            }
            if (!skinned.insert({node.mesh, node.skin}).second) continue;
            const Skin& skin = model_.skins[static_cast<std::size_t>(node.skin)];
            for (const MeshPart& part : mesh.parts) {
                for (std::size_t j = 0; j < part.joint_bounds.size(); ++j) {
                    if (part.joint_bounds[j].empty()) continue;
                    const Mat4& joint = matrices[static_cast<std::size_t>(skin.joints[j])];
                    model_.bounds.include(transform(joint * skin.inverse_bind[j], part.joint_bounds[j]));
                }
            }
        }
    }

    Options options_;
    GltfFile file_;
    const cgltf_data& gltf_;
    const ImagePrepare& prepare_;
    ModelData model_;
    Pose root_;
    std::set<std::string> ignored_;
    std::vector<int> node_index_;  // by node of the file; -1: not used
    std::vector<const cgltf_node*> order_;  // by node of the model
    std::size_t max_joints_ = 0;
    std::map<std::tuple<const cgltf_image*, ImageUsage, ImageFilter, ImageWrap>, std::shared_ptr<const ImageData>>
        images_;
    std::uint64_t image_bytes_ = 0;
};

}  // namespace

Result<ModelData> parse_model(const AssetSource& source, const ImagePrepare& prepare) {
    try {
        Importer importer(source, prepare);
        ModelData model = importer.run();
        if (!importer.ignored().empty()) {
            std::string list;
            for (const std::string& name : importer.ignored())
                list += (list.empty() ? "" : ", ") + name;
            log::warn("model \"{}\": not supported and left out: {}", source.info.id.str(), list);
        }
        return model;
    } catch (const std::bad_alloc&) {
        return Error{"there is not enough memory for the model"};
    } catch (const std::exception& e) { return Error{e.what()}; }
}

}  // namespace maze

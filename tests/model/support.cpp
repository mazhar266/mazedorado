#include "support.hpp"

#include <cmath>

using namespace maze;

namespace {
void big_endian(Bytes& out, std::uint32_t v) {
    for (int shift = 24; shift >= 0; shift -= 8)
        out.push_back(static_cast<std::byte>(v >> shift));
}
void text(Bytes& out, std::string_view s) {
    for (char c : s)
        out.push_back(static_cast<std::byte>(c));
}
void chunk(Bytes& out, std::string_view name, const Bytes& data) {
    big_endian(out, static_cast<std::uint32_t>(data.size()));
    text(out, name);
    out.insert(out.end(), data.begin(), data.end());
    big_endian(out, 0);
}
}  // namespace

Bytes make_png(int width, int height, const std::vector<std::uint8_t>& pixels) {
    const auto w = static_cast<std::size_t>(width), h = static_cast<std::size_t>(height);
    const std::size_t channels = pixels.size() / (w * h), row = w * channels;
    Bytes header;
    big_endian(header, static_cast<std::uint32_t>(width));
    big_endian(header, static_cast<std::uint32_t>(height));
    for (int v : {8, channels == 4 ? 6 : 2, 0, 0, 0})
        header.push_back(static_cast<std::byte>(v));
    // One block without compression for each row.
    Bytes data{std::byte{0x78}, std::byte{0x01}};
    for (std::size_t y = 0; y < h; ++y) {
        const std::size_t size = row + 1;
        for (std::size_t v : {std::size_t{y + 1 == h}, size & 255, size >> 8, ~size & 255, (~size >> 8) & 255})
            data.push_back(static_cast<std::byte>(v));
        data.push_back(std::byte{0});  // no filter
        for (std::size_t x = 0; x < row; ++x)
            data.push_back(static_cast<std::byte>(pixels[y * row + x]));
    }
    big_endian(data, 0);
    Bytes out;
    for (int v : {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A})
        out.push_back(static_cast<std::byte>(v));
    chunk(out, "IHDR", header);
    chunk(out, "IDAT", data);
    chunk(out, "IEND", {});
    return out;
}

Bytes make_hdr(int width, int height, const std::vector<std::uint8_t>& rgbe) {
    Bytes out;
    text(out,
         "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y " + std::to_string(height) + " +X " + std::to_string(width) + "\n");
    for (std::uint8_t v : rgbe)
        out.push_back(static_cast<std::byte>(v));
    return out;
}

Json add_square(GlbWriter& w, int& indices) {
    indices = w.accessor("SCALAR", std::vector<std::uint16_t>{0, 1, 2, 0, 2, 3});
    return {{"POSITION", w.accessor("VEC3", std::vector<float>{0, 0, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0})},
            {"NORMAL", w.accessor("VEC3", std::vector<float>{0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1})},
            {"TEXCOORD_0", w.accessor("VEC2", std::vector<float>{0, 1, 1, 1, 1, 0, 0, 0})}};
}

Json add_grid(GlbWriter& w, int n, int& indices) {
    std::vector<float> positions, uvs;
    std::vector<std::uint32_t> list;
    for (int y = 0; y <= n; ++y) {
        for (int x = 0; x <= n; ++x) {
            const float u = static_cast<float>(x) / static_cast<float>(n),
                        v = static_cast<float>(y) / static_cast<float>(n);
            positions.insert(positions.end(), {u * 10, std::sin(u * 7) * std::cos(v * 5), v * 10});
            uvs.insert(uvs.end(), {u, v});
            if (x == n || y == n) continue;
            const auto i = static_cast<std::uint32_t>(y * (n + 1) + x), below = i + static_cast<std::uint32_t>(n) + 1;
            list.insert(list.end(), {i, below, below + 1, i, below + 1, i + 1});
        }
    }
    indices = w.accessor("SCALAR", list);
    return {{"POSITION", w.accessor("VEC3", positions)}, {"TEXCOORD_0", w.accessor("VEC2", uvs)}};
}

GlbWriter rich_model() {
    GlbWriter w;
    int indices = 0;
    Json square = add_square(w, indices);
    square["JOINTS_0"] = w.accessor("VEC4", std::vector<std::uint8_t>{0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0});
    square["WEIGHTS_0"] = w.accessor("VEC4", std::vector<float>{1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0});
    square["COLOR_0"] = w.accessor("VEC3", std::vector<std::uint8_t>{255, 0, 0, 0, 255, 0, 0, 0, 255, 9, 9, 9}, true);
    w.mesh(square, indices, {{"material", 0}});  // node 0
    w.json["nodes"][0]["skin"] = 0;
    w.json["nodes"][0]["name"] = "body";
    w.add("nodes", {{"name", "hip"}, {"children", {2}}});
    w.add("nodes", {{"name", "head"}, {"translation", {0, 1, 0}}});
    const float s = std::sqrt(0.5f);
    w.add("skins", {{"joints", {1, 2}},
                    {"inverseBindMatrices",
                     w.accessor("MAT4", std::vector<float>{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0,  0, 1,
                                                           1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, -1, 0, 1})}});

    int grid_indices = 0;
    const Json grid = add_grid(w, 8, grid_indices);
    w.mesh(grid, grid_indices, {{"material", 1}});  // node 3
    w.json["nodes"][3]["matrix"] = {2, 0, 0, 0, 0, 2, 0, 0, 0, 0, 2, 0, 5, 0, 0, 1};

    const Bytes png = make_png(2, 2, {255, 0, 0, 0, 255, 0, 0, 0, 255, 255, 255, 255});
    const int image = w.view(png.data(), png.size());
    w.add("images", {{"bufferView", image}, {"mimeType", "image/png"}, {"name", "colours"}});
    w.add("samplers", {{"magFilter", 9728}, {"wrapS", 33071}, {"wrapT", 33071}});
    w.add("textures", {{"source", 0}, {"sampler", 0}});
    w.add("materials",
          {{"name", "skin"},
           {"pbrMetallicRoughness", {{"baseColorFactor", {0.5, 0.25, 1, 1}}, {"baseColorTexture", {{"index", 0}}}}},
           {"emissiveFactor", {1, 0.5, 0}},
           {"extensions", {{"KHR_materials_emissive_strength", {{"emissiveStrength", 4}}}}}});
    w.add("materials", {{"name", "ground"},
                        {"pbrMetallicRoughness", {{"metallicFactor", 0.25}, {"roughnessFactor", 0.5}}},
                        {"normalTexture", {{"index", 0}, {"scale", 0.5}}},
                        {"alphaMode", "MASK"},
                        {"alphaCutoff", 0.25},
                        {"doubleSided", true}});

    const int times = w.accessor("SCALAR", std::vector<float>{0, 1, 2});
    const int turn = w.accessor("VEC4", std::vector<float>{0, 0, 0, 1, 0, 0, s, s, 0, 0, 0, 1});
    const int move = w.accessor("VEC3", std::vector<float>{0, 0, 0, 0, 1, 0, 0, 0, 0});
    w.add("animations",
          {{"name", "wave"},
           {"samplers",
            {{{"input", times}, {"output", turn}}, {{"input", times}, {"output", move}, {"interpolation", "STEP"}}}},
           {"channels",
            {{{"sampler", 0}, {"target", {{"node", 2}, {"path", "rotation"}}}},
             {{"sampler", 1}, {"target", {{"node", 1}, {"path", "translation"}}}}}}});
    w.add("scenes", {{"nodes", {0, 1, 3}}});
    w.json["scene"] = 0;
    return w;
}

void check_model(const ModelData& model) {
    const auto below = [](int index, std::size_t size) { return index >= -1 && index < static_cast<int>(size); };
    bool good = model.material_names.size() == model.materials.size();
    for (std::size_t i = 0; i < model.nodes.size(); ++i) {
        const ModelNode& node = model.nodes[i];
        good = good && below(node.parent, i) && below(node.mesh, model.meshes.size()) &&
               below(node.skin, model.skins.size()) && std::isfinite(length(node.local.position)) &&
               std::abs(dot(node.local.rotation, node.local.rotation) - 1.0f) < 1e-3f;
        if (node.skin < 0 || node.mesh < 0 || !good) continue;
        for (const MeshPart& part : model.meshes[static_cast<std::size_t>(node.mesh)].parts)
            good = good && part.joint_bounds.size() <= model.skins[static_cast<std::size_t>(node.skin)].joints.size();
    }
    for (const Skin& skin : model.skins) {
        good = good && skin.joints.size() == skin.inverse_bind.size();
        for (int joint : skin.joints)
            good = good && joint >= 0 && below(joint, model.nodes.size());
    }
    for (const Mesh& mesh : model.meshes) {
        for (const MeshPart& part : mesh.parts) {
            good = good && !part.vertices.empty() && !part.lods.empty() && part.lods.size() <= kMaxLods &&
                   (part.skin.empty() || part.skin.size() == part.vertices.size()) &&
                   below(part.material, model.materials.size()) && !part.bounds.empty();
            for (std::uint32_t index : part.indices)
                good = good && index < part.vertices.size();
            for (std::size_t i = 0; i < part.lods.size(); ++i) {
                const MeshLod& lod = part.lods[i];
                good = good && lod.index_count > 0 && lod.index_count % 3 == 0 &&
                       lod.first_index + std::size_t{lod.index_count} <= part.indices.size() &&
                       (i == 0 ? lod.error == 0.0f : lod.error >= part.lods[i - 1].error);
            }
            for (const Vertex& v : part.vertices)
                good = good && std::abs(length(v.normal) - 1.0f) < 1e-3f &&
                       std::abs(length(v.tangent.xyz()) - 1.0f) < 1e-3f && std::abs(v.tangent.w) == 1.0f &&
                       std::isfinite(v.uv.x + v.uv.y + v.uv2.x + v.uv2.y) && part.bounds.contains(v.position);
            for (const VertexSkin& v : part.skin)
                good = good && std::abs(v.weights[0] + v.weights[1] + v.weights[2] + v.weights[3] - 1.0f) < 1e-3f;
        }
    }
    for (const ModelAnimation& animation : model.animations) {
        good = good && !animation.name.empty();
        for (const AnimationChannel& c : animation.channels) {
            good = good && c.node >= 0 && below(c.node, model.nodes.size()) && !c.times.empty() &&
                   c.values.size() == c.times.size() * (c.interpolation == Interpolation::Cubic ? 3 : 1) &&
                   std::is_sorted(c.times.begin(), c.times.end()) && c.times.back() <= animation.duration;
        }
    }
    CHECK(good);
}

bool same_model(const ModelData& a, const ModelData& b) {
    if (a.nodes.size() != b.nodes.size() || a.meshes.size() != b.meshes.size() || !(a.bounds == b.bounds) ||
        a.animations.size() != b.animations.size())
        return false;
    for (std::size_t i = 0; i < a.nodes.size(); ++i)
        if (!(a.nodes[i].local == b.nodes[i].local) || a.nodes[i].name != b.nodes[i].name) return false;
    for (std::size_t m = 0; m < a.meshes.size(); ++m) {
        if (a.meshes[m].parts.size() != b.meshes[m].parts.size()) return false;
        for (std::size_t p = 0; p < a.meshes[m].parts.size(); ++p) {
            const MeshPart &x = a.meshes[m].parts[p], &y = b.meshes[m].parts[p];
            if (x.vertices != y.vertices || x.skin != y.skin || x.indices != y.indices || x.lods != y.lods ||
                x.joint_bounds != y.joint_bounds)
                return false;
        }
    }
    for (std::size_t i = 0; i < a.animations.size(); ++i)
        for (std::size_t c = 0; c < a.animations[i].channels.size(); ++c)
            if (a.animations[i].channels[c].values != b.animations[i].channels[c].values) return false;
    return true;
}

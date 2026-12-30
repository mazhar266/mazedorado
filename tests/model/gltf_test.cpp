#include <meshoptimizer.h>

#include <algorithm>
#include <cmath>
#include <tuple>

#include "maze/core/log.hpp"
#include "maze/platform/files.hpp"
#include "support.hpp"

using namespace maze;

namespace {

const MeshPart& only_part(const ModelData& model) {
    REQUIRE(model.meshes.size() >= 1);
    REQUIRE(model.meshes[0].parts.size() == 1);
    return model.meshes[0].parts[0];
}
std::string last_warning() {
    for (const auto& messages = log::recent(); auto it : std::vector(messages.rbegin(), messages.rend()))
        if (it.level == log::Level::Warn) return it.text;
    return {};
}
// Positions of all corners, triangle by triangle, each one beginning with its smallest corner, sorted.
std::vector<std::array<float, 9>> triangles(const MeshPart& part) {
    std::vector<std::array<float, 9>> out;
    for (std::size_t i = 0; i < part.lods[0].index_count; i += 3) {
        std::array<Vec3, 3> p;
        for (std::size_t k = 0; k < 3; ++k)
            p[k] = part.vertices[part.indices[i + k]].position;
        const auto less = [](Vec3 a, Vec3 b) { return std::tie(a.x, a.y, a.z) < std::tie(b.x, b.y, b.z); };
        std::rotate(p.begin(), std::min_element(p.begin(), p.end(), less), p.end());
        out.push_back({p[0].x, p[0].y, p[0].z, p[1].x, p[1].y, p[1].z, p[2].x, p[2].y, p[2].z});
    }
    std::sort(out.begin(), out.end());
    return out;
}

}  // namespace

TEST_CASE("a model with everything") {
    const ModelData model = good_model(rich_model());
    check_model(model);
    REQUIRE(model.nodes.size() == 4);
    CHECK(model.find_node("body") == 0);
    CHECK(model.find_node("head") == 2);
    CHECK(model.nodes[2].parent == 1);
    CHECK(model.find_node("tail") == -1);
    CHECK(model.find_node("") == -1);
    CHECK(model.nodes[0].skin == 0);
    CHECK(near(model.nodes[3].local.scale, {2, 2, 2}));
    CHECK(near(model.nodes[3].local.position, {5, 0, 0}));

    const MeshPart& body = model.meshes[0].parts[0];
    CHECK(body.vertices.size() == 4);
    REQUIRE(body.joint_bounds.size() == 2);
    CHECK(body.joint_bounds[0].max == Vec3{1, 0, 0});
    CHECK(body.joint_bounds[1].min == Vec3{0, 1, 0});
    const auto blue = std::find_if(body.vertices.begin(), body.vertices.end(),
                                   [](const Vertex& v) { return v.position == Vec3{1, 1, 0}; });
    REQUIRE(blue != body.vertices.end());
    CHECK(blue->color == Color{0, 0, 255, 255});

    REQUIRE(model.materials.size() == 2);
    CHECK(model.material_names[1] == "ground");
    const MaterialData &skin = model.materials[0], &ground = model.materials[1];
    CHECK(skin.base_color == Vec4{0.5f, 0.25f, 1, 1});
    CHECK(skin.metallic == 1);  // glTF's default, unlike that of the material file
    CHECK(skin.emissive == Vec3{4, 2, 0});
    REQUIRE(skin.base_color_image.get());
    CHECK(skin.base_color_image.get()->filter == ImageFilter::Nearest);
    CHECK(skin.base_color_image.get()->wrap == ImageWrap::Clamp);
    CHECK(skin.base_color_image.get()->pixels[4 * 3] == std::byte{255});
    CHECK(ground.normal_image.get()->usage == ImageUsage::Normal);
    CHECK(ground.normal_scale == 0.5f);
    CHECK(ground.alpha_mode == AlphaMode::Mask);
    CHECK(ground.alpha_cutoff == 0.25f);
    CHECK(ground.double_sided);
    CHECK(ground.metallic == 0.25f);

    REQUIRE(model.animations.size() == 1);
    CHECK(model.find_animation("wave") == 0);
    CHECK(model.animations[0].duration == 2);
    CHECK(model.animations[0].channels[1].interpolation == Interpolation::Step);
    CHECK(model.bounds.max.x == doctest::Approx(25));  // the grid: 10 metres, twice as large, 5 to the side
}

TEST_CASE("missing normals are flat, and what is there twice is joined") {
    GlbWriter w;
    // Two triangles with a common edge and an angle of 90 degrees.
    const int positions = w.accessor("VEC3", std::vector<float>{0, 0, 0, 1, 0, 0, 1, 1, 0, 1, 0, -1});
    w.mesh({{"POSITION", positions}}, w.accessor("SCALAR", std::vector<std::uint8_t>{0, 1, 2, 1, 3, 2}));
    const ModelData model = good_model(w);
    const MeshPart& part = only_part(model);
    CHECK(part.vertices.size() == 6);
    CHECK(part.lods.size() == 1);
    for (std::size_t i = 0; i < 6; ++i) {
        const Vec3 n = part.vertices[part.indices[i]].normal;
        CHECK((n == Vec3{0, 0, 1} || n == Vec3{1, 0, 0}));
        CHECK(part.vertices[part.indices[i]].normal == part.vertices[part.indices[i / 3 * 3]].normal);
    }

    GlbWriter doubled;  // no indices: six corners, four different ones
    doubled.mesh({{"POSITION", doubled.accessor("VEC3", std::vector<float>{0, 0, 0, 1, 0, 0, 1, 1, 0,  //
                                                                           0, 0, 0, 1, 1, 0, 0, 1, 0})}});
    CHECK(only_part(good_model(doubled)).vertices.size() == 4);
}

TEST_CASE("made tangents follow the picture") {
    for (const bool mirrored : {false, true}) {
        CAPTURE(mirrored);
        GlbWriter w;
        int indices = 0;
        Json square = add_square(w, indices);
        if (mirrored) square["TEXCOORD_0"] = w.accessor("VEC2", std::vector<float>{1, 1, 0, 1, 0, 0, 1, 0});
        w.mesh(square, indices);
        const ModelData model = good_model(w);
        for (const Vertex& v : only_part(model).vertices) {
            CHECK(near(v.tangent.xyz(), {mirrored ? -1.0f : 1.0f, 0, 0}));
            CHECK(near(cross(v.normal, v.tangent.xyz()) * v.tangent.w, {0, 1, 0}));  // to the top of the picture
        }
    }
    // Half of the square is mirrored: the vertices between the halves are there twice.
    GlbWriter w;
    w.mesh({{"POSITION", w.accessor("VEC3", std::vector<float>{0, 0, 0, 1, 0, 0, 2, 0, 0, 0, 1, 0, 1, 1, 0, 2, 1, 0})},
            {"NORMAL", w.accessor("VEC3", std::vector<float>{0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1})},
            {"TEXCOORD_0", w.accessor("VEC2", std::vector<float>{0, 1, 1, 1, 0, 1, 0, 0, 1, 0, 0, 0})}},
           w.accessor("SCALAR", std::vector<std::uint16_t>{0, 1, 4, 0, 4, 3, 1, 2, 5, 1, 5, 4}));
    CHECK(only_part(good_model(w)).vertices.size() == 8);
}

TEST_CASE("tangents of a file are kept, and come from the UV set of the normal map otherwise") {
    GlbWriter w;
    int indices = 0;
    Json square = add_square(w, indices);
    square["TANGENT"] = w.accessor("VEC4", std::vector<float>{0, 2, 0, -1, 0, 2, 0, -1, 0, 2, 0, -1, 0, 2, 0, -1});
    w.mesh(square, indices);
    const ModelData given = good_model(w);
    CHECK(only_part(given).vertices[0].tangent == Vec4{0, 1, 0, -1});

    GlbWriter second = rich_model();
    int second_indices = 0;
    Json turned = add_square(second, second_indices);
    turned["TEXCOORD_1"] = second.accessor("VEC2", std::vector<float>{0, 0, 0, 1, 1, 1, 1, 0});  // u goes up
    second.json["materials"][1]["normalTexture"]["texCoord"] = 1;
    second.json["meshes"][0]["primitives"][0] = {{"attributes", turned}, {"indices", second_indices}, {"material", 1}};
    const ModelData model = good_model(second);
    CHECK(model.materials[1].normal_image.uv_set == 1);
    CHECK(near(model.meshes[0].parts[0].vertices[0].tangent.xyz(), {0, 1, 0}));
}

TEST_CASE("strips and fans become triangles; points and lines are left out") {
    const std::vector<float> positions{0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 1, 0, 0, 2, 0};
    GlbWriter strip, fan, points;
    strip.mesh({{"POSITION", strip.accessor("VEC3", positions)}}, -1, {{"mode", 5}});
    const ModelData model = good_model(strip);
    CHECK(only_part(model).lods[0].index_count == 9);
    for (const Vertex& v : only_part(model).vertices)
        CHECK(v.normal == Vec3{0, 0, 1});  // all three have the same front side

    fan.mesh({{"POSITION", fan.accessor("VEC3", std::vector<float>{0, 0, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0})}}, -1,
             {{"mode", 6}});
    CHECK(triangles(only_part(good_model(fan))) ==
          std::vector<std::array<float, 9>>{{0, 0, 0, 1, 0, 0, 1, 1, 0}, {0, 0, 0, 1, 1, 0, 0, 1, 0}});

    points.mesh({{"POSITION", points.accessor("VEC3", positions)}}, -1, {{"mode", 0}});
    points.json["extensionsUsed"] = {"KHR_lights_punctual"};
    CHECK(good_model(points).meshes[0].parts.empty());
    CHECK(last_warning() == "model \"models/test\": not supported and left out: KHR_lights_punctual, points and lines");
}

TEST_CASE("quantized and compressed meshes") {
    GlbWriter plain;
    int indices = 0;
    const Json grid = add_grid(plain, 20, indices);
    plain.mesh(grid, indices);
    const ModelData expected = good_model(plain);

    // The same mesh through the encoders of meshoptimizer.
    std::vector<float> positions(21 * 21 * 3);
    std::memcpy(positions.data(), plain.bin.data() + plain.json["bufferViews"][1]["byteOffset"].get<std::size_t>(),
                positions.size() * 4);
    std::vector<std::uint32_t> list(20 * 20 * 6);
    std::memcpy(list.data(), plain.bin.data(), list.size() * 4);
    std::vector<unsigned char> packed_positions(meshopt_encodeVertexBufferBound(21 * 21, 12));
    packed_positions.resize(
        meshopt_encodeVertexBuffer(packed_positions.data(), packed_positions.size(), positions.data(), 21 * 21, 12));
    std::vector<unsigned char> packed_indices(meshopt_encodeIndexBufferBound(list.size(), 21 * 21));
    packed_indices.resize(
        meshopt_encodeIndexBuffer(packed_indices.data(), packed_indices.size(), list.data(), list.size()));

    for (const std::string extension : {"EXT_meshopt_compression", "KHR_meshopt_compression"}) {
        CAPTURE(extension);
        GlbWriter w;
        const auto compressed = [&](const std::vector<unsigned char>& data, std::size_t count, std::size_t stride,
                                    const char* mode) {
            const int view = w.view(data.data(), data.size());
            Json& j = w.json["bufferViews"][static_cast<std::size_t>(view)];
            const Json place = j;
            j = {{"buffer", 1}, {"byteLength", count * stride}};
            j["extensions"][extension] = {{"buffer", 0},
                                          {"byteOffset", place["byteOffset"]},
                                          {"byteLength", place["byteLength"]},
                                          {"byteStride", stride},
                                          {"count", count},
                                          {"mode", mode}};
            return view;
        };
        const int p = compressed(packed_positions, 21 * 21, 12, "ATTRIBUTES");
        const int i = compressed(packed_indices, list.size(), 4, "TRIANGLES");
        w.json["bufferViews"][static_cast<std::size_t>(p)]["byteStride"] = 12;
        w.json["buffers"] = {{{"byteLength", w.bin.size()}}, {{"byteLength", 100000}}};
        w.add("accessors", {{"bufferView", p}, {"componentType", 5126}, {"type", "VEC3"}, {"count", 21 * 21}});
        w.add("accessors", {{"bufferView", i}, {"componentType", 5125}, {"type", "SCALAR"}, {"count", list.size()}});
        w.mesh({{"POSITION", 0}}, 1);
        w.json["extensionsRequired"] = {extension};
        CHECK(triangles(only_part(good_model(w))) == triangles(only_part(expected)));

        // Broken data gives an error.
        w.bin[0] = std::byte{0};
        CHECK(read_model(w.glb()).error().find("compressed data is broken") != std::string::npos);
        w.json["bufferViews"][0]["extensions"][extension]["count"] = 4000000000u;
        CHECK_FALSE(read_model(w.glb()).ok());
        w.json["bufferViews"][0]["extensions"][extension]["byteStride"] = 13;
        CHECK_FALSE(read_model(w.glb()).ok());
    }

    GlbWriter q;  // 16 and 8 bit numbers, turned into metres by the node
    q.mesh({{"POSITION", q.accessor("VEC3", std::vector<std::int16_t>{0, 0, 0, 100, 0, 0, 0, 100, 0})},
            {"NORMAL", q.accessor("VEC3", std::vector<std::int8_t>{0, 0, 127, 0, 0, 127, 0, 0, 127}, true)},
            {"TEXCOORD_0", q.accessor("VEC2", std::vector<std::uint16_t>{0, 0, 65535, 0, 0, 65535}, true)}});
    q.json["nodes"][0]["scale"] = {0.01, 0.01, 0.01};
    q.json["extensionsRequired"] = {"KHR_mesh_quantization"};
    const ModelData model = good_model(q);
    CHECK(near(model.bounds.max, {1, 1, 0}));
    CHECK(only_part(model).vertices[0].normal == Vec3{0, 0, 1});
    CHECK(std::any_of(only_part(model).vertices.begin(), only_part(model).vertices.end(),
                      [](const Vertex& v) { return v.uv == Vec2{1, 0}; }));
}

TEST_CASE("sparse accessors replace single values") {
    GlbWriter w;
    int indices = 0;
    const Json square = add_square(w, indices);
    const std::uint8_t which = 2;
    const float value[3] = {5, 5, 5};
    const int i = w.view(&which, 1), v = w.view(value, sizeof value);
    w.json["accessors"][square["POSITION"].get<std::size_t>()]["sparse"] = {
        {"count", 1}, {"indices", {{"bufferView", i}, {"componentType", 5121}}}, {"values", {{"bufferView", v}}}};
    w.mesh(square, indices);
    CHECK(good_model(w).bounds.max == Vec3{5, 5, 5});
    w.bin[w.json["bufferViews"][static_cast<std::size_t>(i)]["byteOffset"].get<std::size_t>()] = std::byte{4};
    CHECK(read_model(w.glb()).error() == "mesh 0 '': POSITION: a sparse index is too large");
}

TEST_CASE("joints and weights") {
    GlbWriter w = rich_model();
    // Eight joints for each vertex: the four strongest stay, and their sum becomes 1.
    std::vector<std::uint8_t> joints0, joints1;
    std::vector<float> weights0, weights1;
    for (int i = 0; i < 4; ++i) {
        joints0.insert(joints0.end(), {0, 1, 0, 1});
        weights0.insert(weights0.end(), {0.05f, 0.1f, 0.0f, 0.05f});
        joints1.insert(joints1.end(), {1, 0, 200, 0});
        weights1.insert(weights1.end(), {0.4f, 0.2f, 0.0f, 0.1f});
    }
    Json& attributes = w.json["meshes"][0]["primitives"][0]["attributes"];
    attributes["JOINTS_0"] = w.accessor("VEC4", joints0);
    attributes["WEIGHTS_0"] = w.accessor("VEC4", weights0);
    attributes["JOINTS_1"] = w.accessor("VEC4", joints1);
    attributes["WEIGHTS_1"] = w.accessor("VEC4", weights1);
    const ModelData model = good_model(w);
    const VertexSkin& v = model.meshes[0].parts[0].skin[0];
    CHECK(v.joints == std::array<std::uint16_t, 4>{1, 0, 1, 0});
    CHECK(v.weights[0] == doctest::Approx(0.5));
    CHECK(v.weights[1] == doctest::Approx(0.25));

    weights1[2] = 0.1f;  // now joint 200 counts
    attributes["WEIGHTS_1"] = w.accessor("VEC4", weights1);
    CHECK(read_model(w.glb()).error() == "mesh 0 '': a vertex uses a joint that no skin has");
}

TEST_CASE("nodes: order, scenes, matrices and mirrored scales") {
    GlbWriter w;
    int indices = 0;
    const Json square = add_square(w, indices);
    w.mesh(square, indices);  // 0: child of 2
    w.add("nodes", {{"name", "other scene"}, {"mesh", 0}});
    w.add("nodes", {{"name", "top"}, {"children", {3, 0}}, {"scale", {-2, 1, 1}}});
    // Turned by 90 degrees about y, and mirrored in x.
    w.add("nodes", {{"name", "matrix"}, {"matrix", {0, 0, 3, 0, 0, 1, 0, 0, 1, 0, 0, 0, 7, 8, 9, 1}}});
    w.add("scenes", {{"nodes", {1}}});
    w.add("scenes", {{"nodes", {2}}});
    w.json["scene"] = 1;
    const ModelData model = good_model(w);
    REQUIRE(model.nodes.size() == 3);
    CHECK(model.nodes[0].name == "top");
    CHECK(model.nodes[0].local.scale == Vec3{-2, 1, 1});
    CHECK(model.nodes[1].name == "matrix");
    CHECK(model.nodes[1].parent == 0);
    CHECK(model.nodes[2].parent == 0);
    CHECK(near(model.bounds.min, {-2, 0, 0}));

    const Mat4 matrix = model.nodes[1].local.matrix();
    CHECK(near(transform_vector(matrix, {1, 0, 0}), {0, 0, 3}));
    CHECK(near(transform_vector(matrix, {0, 1, 0}), {0, 1, 0}));
    CHECK(near(transform_vector(matrix, {0, 0, 1}), {1, 0, 0}));
    CHECK(near(transform_point(matrix, {}), {7, 8, 9}));

    // Joints outside the scene are added.
    GlbWriter skin = rich_model();
    skin.json["scenes"][0]["nodes"] = {0};
    const ModelData with_joints = good_model(skin);
    CHECK(with_joints.nodes.size() == 3);
    CHECK(with_joints.skins[0].joints == std::vector<int>{1, 2});
}

TEST_CASE("one mesh at many places") {
    GlbWriter w;
    int indices = 0;
    const Json square = add_square(w, indices);
    const int node = w.mesh(square, indices);
    const int positions = w.accessor("VEC3", std::vector<float>{0, 0, 0, 10, 0, 0, 0, 5, 0});
    const float r = std::sqrt(0.5f);
    const int turns = w.accessor("VEC4", std::vector<float>{0, 0, 0, 1, 0, 0, r, r, 0, 0, 0, 1});
    const int scales = w.accessor("VEC3", std::vector<float>{1, 1, 1, 2, 2, 2, 1, 1, 1});
    w.json["nodes"][static_cast<std::size_t>(node)]["translation"] = {100, 0, 0};
    w.json["nodes"][static_cast<std::size_t>(node)]["extensions"]["EXT_mesh_gpu_instancing"]["attributes"] = {
        {"TRANSLATION", positions}, {"ROTATION", turns}, {"SCALE", scales}};
    w.json["extensionsUsed"] = {"EXT_mesh_gpu_instancing"};
    w.json["extensionsRequired"] = {"EXT_mesh_gpu_instancing"};
    const ModelData model = good_model(w);
    REQUIRE(model.nodes.size() == 1);
    REQUIRE(model.nodes[0].instances.size() == 3);
    CHECK(near(transform_point(model.nodes[0].instances[1], {1, 0, 0}), {10, 2, 0}));  // turned by 90 degrees about z
    CHECK(near(model.bounds.min, {100, 0, 0}));
    CHECK(near(model.bounds.max, {110, 6, 0}));

    const int fewer = w.accessor("VEC3", std::vector<float>{1, 1, 1});
    w.json["nodes"][static_cast<std::size_t>(node)]["extensions"]["EXT_mesh_gpu_instancing"]["attributes"]["SCALE"] =
        fewer;
    CHECK_FALSE(read_model(w.glb()).ok());
}

TEST_CASE("the options scale and rotation change the model as a whole, with its animations") {
    const GlbWriter w = rich_model();
    const ModelData plain = good_model(w);
    const ModelData model = good_model(w, {{"scale", 0.5}, {"rotation", {0, 90, 0}}});
    const Mat4 change = Mat4::trs({}, Quat::from_euler({0, 90, 0}), {0.5f, 0.5f, 0.5f});
    const auto matrices = [](const ModelData& m, bool animated) {
        std::vector<Pose> local;
        for (const ModelNode& node : m.nodes)
            local.push_back(node.local);
        for (const AnimationChannel& c : m.animations[0].channels) {
            if (!animated) break;
            const Vec4 v = c.values[1];
            Pose& pose = local[static_cast<std::size_t>(c.node)];
            if (c.path == ChannelPath::Rotation)
                pose.rotation = {v.x, v.y, v.z, v.w};
            else
                pose.position = v.xyz();
        }
        return node_matrices(m, local);
    };
    for (const bool animated : {false, true}) {
        const std::vector<Mat4> a = matrices(plain, animated), b = matrices(model, animated);
        for (std::size_t i = 0; i < a.size(); ++i)
            CHECK(near(transform_point(change * a[i], {1, 2, 3}), transform_point(b[i], {1, 2, 3})));
    }

    CHECK(read_model(w.glb(), {{"scale", 0}}).error() == "option \"scale\" must be a number more than 0");
    CHECK(read_model(w.glb(), {{"rotation", 90}}).error() == "option \"rotation\" must be three angles, [x, y, z]");
    CHECK(read_model(w.glb(), {{"size", 1}}).error() == "unknown model option 'size'");
}

TEST_CASE("events of animations come from the manifest") {
    const GlbWriter w = rich_model();
    const ModelData model = good_model(w, {{"events", Json::parse(R"({"wave": [
        {"time": 2, "name": "end"}, {"time": 0.5, "name": "step"}, {"time": 1.5, "name": "step"}]})")}});
    CHECK(model.animations[0].events ==
          std::vector<AnimationEvent>{{0.5f, "step", 0}, {1.5f, "step", 1}, {2, "end", 0}});
    const auto error = [&](const char* events) {
        const Result<ModelData> result = read_model(w.glb(), {{"events", Json::parse(events)}});
        return result ? std::string() : result.error();
    };
    CHECK(error("[]") == "option \"events\" must be an object with names of animations");
    CHECK(error(R"({"run": []})") == "option \"events\": the model has no animation 'run'");
    CHECK(error(R"({"wave": [{"time": 2.5, "name": "late"}]})") ==
          "option \"events\": 'late' comes at 2.5 seconds, but animation 'wave' ends at 2");
    CHECK(error(R"({"wave": [{"time": -1, "name": "a"}]})") ==
          "option \"events\", animation 'wave': \"time\" must be a number of at least 0");
    CHECK(error(R"({"wave": [{"time": 1}]})") ==
          "option \"events\", animation 'wave': \"name\" must be a text that is not empty");
    CHECK(error(R"({"wave": [{"time": 1, "name": "a", "sound": "b"}]})") ==
          "option \"events\", animation 'wave': unknown key 'sound'");
}

TEST_CASE("texture transforms") {
    GlbWriter w = rich_model();
    // The example of KHR_texture_transform: the lower left quarter of the picture, turned by 90 degrees.
    w.json["materials"][0]["pbrMetallicRoughness"]["baseColorTexture"]["extensions"]["KHR_texture_transform"] = {
        {"offset", {0, 1}}, {"rotation", 1.57079632679}, {"scale", {0.5, 0.5}}, {"texCoord", 1}};
    const ModelData model = good_model(w);
    const MaterialData& m = model.materials[0];
    CHECK(m.base_color_image.uv_set == 1);
    CHECK(m.uv_rotation == doctest::Approx(90));
    const auto same = [&](Vec2 uv, Vec2 expected) { return length(transform_uv(m, uv) - expected) < 1e-5f; };
    CHECK(same({0, 0}, {0, 1}));
    CHECK(same({1, 0}, {0, 0.5f}));
    CHECK(same({0, 1}, {0.5f, 1}));
}

TEST_CASE("curved surfaces get levels of detail") {
    GlbWriter w;
    int indices = 0;
    const Json grid = add_grid(w, 60, indices);
    w.mesh(grid, indices);
    // Smooth normals, as from a modelling program.
    const ModelData flat = good_model(w);
    CHECK(only_part(flat).lods.size() >= 3);  // also with flat ones, where no two triangles share a vertex

    std::vector<float> normals;
    for (int y = 0; y <= 60; ++y) {
        for (int x = 0; x <= 60; ++x) {
            const float u = static_cast<float>(x) / 60, v = static_cast<float>(y) / 60;
            const Vec3 n = normalize(cross(Vec3{0, -5 * std::sin(u * 7) * std::sin(v * 5), 10},
                                           Vec3{10, 7 * std::cos(u * 7) * std::cos(v * 5), 0}));
            normals.insert(normals.end(), {n.x, n.y, n.z});
        }
    }
    w.json["meshes"][0]["primitives"][0]["attributes"]["NORMAL"] = w.accessor("VEC3", normals);
    const ModelData model = good_model(w);
    check_model(model);
    const MeshPart& part = only_part(model);
    CHECK(part.vertices.size() == 61 * 61);
    REQUIRE(part.lods.size() >= 5);
    CHECK(part.lods[0].index_count == 60 * 60 * 6);
    const auto cache =
        meshopt_analyzeVertexCache(part.indices.data(), part.lods[0].index_count, part.vertices.size(), 16, 0, 0);
    CHECK(cache.acmr < 0.75f);
    for (std::size_t i = 1; i < part.lods.size(); ++i) {
        const MeshLod& lod = part.lods[i];
        CHECK(lod.index_count * 100 <= part.lods[i - 1].index_count * 86);
        CHECK(lod.error > part.lods[i - 1].error);
        // The largest vertical distance of the middles of the triangles from the true surface, in metres.
        float distance = 0;
        for (std::size_t t = lod.first_index; t < lod.first_index + lod.index_count; t += 3) {
            Vec3 middle;
            for (std::size_t k = 0; k < 3; ++k)
                middle += part.vertices[part.indices[t + k]].position / 3.0f;
            const float u = middle.x / 10, v = middle.z / 10;
            distance = std::max(distance, std::abs(middle.y - std::sin(u * 7) * std::cos(v * 5)));
        }
        CAPTURE(i);
        CHECK(distance < lod.error * 3 + 0.01f);
        CHECK(lod.error < 2);
    }
}

TEST_CASE("the option simplify") {
    GlbWriter w;
    int indices = 0;
    const Json grid = add_grid(w, 24, indices);
    w.mesh(grid, indices);
    const auto lods = [&](Json options) { return only_part(good_model(w, std::move(options))).lods.size(); };
    CHECK(lods(Json::object()) > 1);
    CHECK(lods({{"simplify", true}}) > 1);
    CHECK(lods({{"simplify", false}}) == 1);
    CHECK(read_model(w.glb(), {{"simplify", 0}}).error() == "option \"simplify\" must be true or false");
}

TEST_CASE("many parts of one large list of vertices take only what they use") {
    GlbWriter w;
    int indices = 0;
    const Json grid = add_grid(w, 100, indices);
    w.mesh(grid, w.accessor("SCALAR", std::vector<std::uint32_t>{0, 101, 102, 5000, 5101, 5102}));
    CHECK(only_part(good_model(w)).vertices.size() == 6);
}

TEST_CASE("models of the Khronos group") {
    const auto load = [](const char* name) {
        Result<Bytes> data = read_bytes(std::filesystem::path(MAZE_TEST_DATA_DIR) / name);
        REQUIRE(data.ok());
        Result<ModelData> model = read_model(std::move(data).value());
        REQUIRE_MESSAGE(model.ok(), (model.ok() ? "" : model.error()));
        check_model(model.value());
        return std::move(model).value();
    };
    const ModelData skin = load("SimpleSkin.gltf");  // its data is in a data: URI
    CHECK(skin.skins[0].joints.size() == 2);
    CHECK(near(skin.bounds.max, {0.5f, 2, 0}));
    CHECK(skin.animations[0].name == "animation_0");
    CHECK(skin.animations[0].duration == 5.5f);

    const ModelData test = load("InterpolationTest.glb");
    REQUIRE(test.animations.size() == 9);
    CHECK(test.animations[static_cast<std::size_t>(test.find_animation("CubicSpline Rotation"))]
              .channels[0]
              .interpolation == Interpolation::Cubic);
}

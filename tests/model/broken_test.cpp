// Files that are wrong, cut off or made to do harm. Run under the address sanitizer too: it also stops the program when
// one block of memory is larger than allowed by its option max_allocation_size_mb.
#include <random>

#include "support.hpp"

using namespace maze;

namespace {

std::string error_of(const Json& json, const std::vector<std::byte>& bin = {}) {
    const Result<ModelData> model = read_model(GlbWriter::pack(json.dump(), bin));
    return model ? "" : model.error();
}
bool has(const std::string& text, std::string_view part) { return text.find(part) != std::string::npos; }

Json triangle_json() {
    GlbWriter w;
    w.mesh({{"POSITION", w.accessor("VEC3", std::vector<float>{0, 0, 0, 1, 0, 0, 0, 1, 0})}});
    w.json["buffers"] = {{{"byteLength", 36}}};
    return w.json;
}
const std::vector<std::byte>& triangle_bin() {
    static const std::vector<std::byte> bin = [] {
        GlbWriter w;
        w.accessor("VEC3", std::vector<float>{0, 0, 0, 1, 0, 0, 0, 1, 0});
        return w.bin;
    }();
    return bin;
}

}  // namespace

TEST_CASE("errors say what is wrong") {
    const auto text = [](std::string_view s) {
        const auto* p = reinterpret_cast<const std::byte*>(s.data());
        const Result<ModelData> model = read_model(Bytes(p, p + s.size()));
        return model ? std::string() : model.error();
    };
    CHECK(text("") == "the file is empty");
    CHECK(has(text("hello, this is no model"), "the JSON part"));
    CHECK(text("glTF") == "the file is cut off");
    CHECK(text(R"({"asset": {"version": "1.0"}})") == "glTF 1.0 is not supported; export the model as glTF 2.0");
    CHECK(text("[1, 2, 3, 4, 5, 6]") == "the file breaks the rules of glTF");

    const Json good = triangle_json();
    REQUIRE(error_of(good, triangle_bin()).empty());
    const auto with = [&](const char* path, Json value) {
        Json j = good;
        j[Json::json_pointer(path)] = std::move(value);
        return error_of(j, triangle_bin());
    };
    CHECK(with("/extensionsRequired", {"KHR_draco_mesh_compression"}) ==
          "the model needs the glTF extension KHR_draco_mesh_compression, which is not supported; export it without "
          "that");
    CHECK(with("/accessors/0/count", 6) == "mesh 0 '': POSITION: the data is too short");
    CHECK(with("/accessors/0/type", "VEC4") == "mesh 0 '': POSITION: the data is too short");
    CHECK(with("/accessors/0/type", "VEC2") == "mesh 0 '': POSITION: wrong number of components");
    CHECK(with("/accessors/0/byteOffset", 9000000000000000000) == "mesh 0 '': POSITION: the data is too short");
    CHECK(with("/bufferViews/0/byteOffset", 8) == "a buffer view is outside its buffer");
    CHECK(with("/bufferViews/0/byteStride", 4) == "mesh 0 '': POSITION: the numbers overlap");
    CHECK(with("/buffers/0/byteLength", 40) == "a buffer is shorter than the file says");
    CHECK(with("/buffers/0/uri", "other.bin") == "no file other.bin");
    CHECK(with("/buffers/0/uri", "data:text/plain,hello") == "a data: URI must be base64");
    CHECK(with("/meshes/0/primitives/0/indices", 0) == "mesh 0 '': indices: wrong number of components");
    CHECK(with("/meshes/0/primitives/0/indices", 7) == "the file breaks the rules of glTF");
    CHECK(with("/nodes/0/children", {0}) == "a node is its own parent");
    CHECK(has(with("/nodes/0/translation", {1e30, 0, 0}), "a transform that is too large"));

    std::vector<std::byte> bin = triangle_bin();
    const float bad = std::numeric_limits<float>::quiet_NaN();
    std::memcpy(bin.data() + 12, &bad, 4);
    CHECK(error_of(good, bin) == "mesh 0 '': POSITION: a number is too large");
}

TEST_CASE("nodes that are their own parents do not hang the program") {
    Json j = triangle_json();
    j["nodes"] = {{{"children", {1}}}, {{"children", {0}}}, {{"mesh", 0}, {"skin", 0}}};
    j["skins"] = {{{"joints", {0, 1}}}};
    CHECK(error_of(j, triangle_bin()) == "a node is its own parent");
    j["nodes"].erase(2);
    CHECK(error_of(j, triangle_bin()) == "a node is its own parent");
}

TEST_CASE("a deep tree of nodes") {
    Json j = triangle_json();
    j["nodes"] = Json::array();
    for (int i = 0; i < 50000; ++i)
        j["nodes"].push_back({{"children", {i + 1}}});
    j["nodes"].push_back({{"mesh", 0}});
    CHECK(error_of(j, triangle_bin()).empty());
}

TEST_CASE("small files that want much memory are refused") {
    constexpr std::string_view kRefused = "far more memory";
    // Accessors without data are all zero, and can claim any length.
    Json zeros = triangle_json();
    zeros["accessors"][0].erase("bufferView");
    zeros["accessors"][0]["count"] = 3000000000u;
    CHECK(has(error_of(zeros, triangle_bin()), kRefused));
    zeros["accessors"][0]["count"] = 9000000000000000000;
    CHECK_FALSE(error_of(zeros, triangle_bin()).empty());

    // The same data in thousands of meshes.
    GlbWriter w;
    int indices = 0;
    const Json grid = add_grid(w, 100, indices);
    const Json primitive = {{"attributes", grid}, {"indices", indices}};
    for (int i = 0; i < 3000; ++i)
        w.add("meshes", {{"primitives", {primitive}}});
    const Result<ModelData> repeated = read_model(w.glb());
    REQUIRE_FALSE(repeated.ok());
    CHECK(has(repeated.error(), kRefused));

    // An animation whose channels all share one long list.
    GlbWriter a;
    const std::vector<float> many(30000, 0.0f);
    const int times = a.accessor("SCALAR", many), values = a.accessor("VEC3", many);
    a.json["accessors"][static_cast<std::size_t>(times)]["count"] = 10000;
    a.add("nodes", Json::object());
    Json channels = Json::array();
    for (int i = 0; i < 20000; ++i)
        channels.push_back({{"sampler", 0}, {"target", {{"node", 0}, {"path", "scale"}}}});
    a.add("animations", {{"samplers", {{{"input", times}, {"output", values}}}}, {"channels", channels}});
    const Result<ModelData> long_animation = read_model(a.glb());
    REQUIRE_FALSE(long_animation.ok());
    CHECK(has(long_animation.error(), kRefused));

    // Thousands of small objects in the JSON become large structures inside cgltf.
    std::string materials = R"({"asset":{"version":"2.0"},"materials":[{})";
    for (int i = 0; i < 1000000; ++i)
        materials += ",{}";
    materials += "]}";
    const Result<ModelData> structures = read_model(GlbWriter::pack(materials, {}));
    REQUIRE_FALSE(structures.ok());
    CHECK(has(structures.error(), "not enough memory"));
}

TEST_CASE("cut off files") {
    const GlbWriter w = rich_model();
    const Bytes whole = w.glb();
    REQUIRE(read_model(whole).ok());
    for (std::size_t size = 0; size < whole.size(); size += size < 200 ? 1 : 37)
        CHECK_FALSE(read_model(Bytes(whole.begin(), whole.begin() + static_cast<std::ptrdiff_t>(size))).ok());
    // Correct sizes in the header, but less data than the JSON part describes.
    const std::string json = Json::parse(w.gltf("")).dump();
    int refused = 0;
    for (std::size_t size = 0; size < w.bin.size(); size += 97) {
        Json j = Json::parse(json);
        j["buffers"][0].erase("uri");
        const auto end = w.bin.begin() + static_cast<std::ptrdiff_t>(size);
        refused += read_model(GlbWriter::pack(j.dump(), Bytes(w.bin.begin(), end))).ok() ? 0 : 1;
    }
    CHECK(refused == static_cast<int>((w.bin.size() + 96) / 97));
}

TEST_CASE("changed files give an error or a model that is still correct") {
    const GlbWriter w = rich_model();
    const Bytes whole = w.glb();
    std::mt19937 random(12345);
    const auto below = [&random](std::size_t n) { return random() % n; };
    const auto check = [](const Bytes& file) {
        const Result<ModelData> model = read_model(file);
        if (model) check_model(model.value());
        return model.ok() ? 1 : 0;
    };
    int loaded = 0;
    SUBCASE("bytes") {
        for (int i = 0; i < 1500; ++i) {
            Bytes file = whole;
            for (std::size_t n = 1 + below(6); n > 0; --n)
                file[below(file.size())] = static_cast<std::byte>(below(256));
            loaded += check(file);
        }
        CHECK(loaded > 20);
    }
    SUBCASE("binary data") {
        for (int i = 0; i < 1500; ++i) {
            GlbWriter changed = w;
            for (std::size_t n = 1 + below(20); n > 0; --n)
                changed.bin[below(changed.bin.size())] = static_cast<std::byte>(below(2) * 0x7f + below(2) * 0x80);
            loaded += check(changed.glb());
        }
        CHECK(loaded > 100);
    }
    SUBCASE("values in the JSON part") {
        const Json flat = Json::parse(w.gltf("")).flatten();
        std::vector<std::string> keys;
        for (const auto& [key, value] : flat.items())
            keys.push_back(key);
        const Json values[] = {
            0,    1,    2,    3,       7,  -1,     255,    65535,    4294967295u,  9223372036854775807,
            1e39, -0.5, true, nullptr, "", "VEC4", "MAT4", "SCALAR", "TEXCOORD_9", 5120,
            5121, 5123, 5125, 5126,    4,  5,      6,      1e-30,    100000000};
        for (int i = 0; i < 2000; ++i) {
            Json changed = flat;
            changed["/buffers/0/uri"] = nullptr;
            for (std::size_t n = 1 + below(3); n > 0; --n)
                changed[keys[below(keys.size())]] = values[below(std::size(values))];
            Json j = changed.unflatten();
            if (j["buffers"].is_array() && j["buffers"][0].is_object() && j["buffers"][0]["uri"].is_null())
                j["buffers"][0].erase("uri");
            loaded += check(GlbWriter::pack(j.dump(), w.bin));
        }
        CHECK(loaded > 100);
    }
}

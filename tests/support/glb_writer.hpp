#pragma once
// Builds small glTF files in memory, so that tests need no model files. `json` is open for everything that has no
// function here:
//
// GlbWriter w;
// const int positions = w.accessor("VEC3", std::vector<float>{0, 0, 0, 1, 0, 0, 0, 1, 0});
// w.json["meshes"].push_back({{"primitives", {{{"attributes", {{"POSITION", positions}}}}}}});
// w.json["nodes"].push_back({{"mesh", 0}});
// write(w.glb());
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#include "maze/core/json.hpp"

class GlbWriter {
public:
    maze::Json json = {{"asset", {{"version", "2.0"}}}};
    std::vector<std::byte> bin;

    // Index of a new buffer view.
    int view(const void* data, std::size_t size) {
        while (bin.size() % 4 != 0)
            bin.push_back(std::byte{0});
        const std::size_t offset = bin.size();
        const auto* bytes = static_cast<const std::byte*>(data);
        bin.insert(bin.end(), bytes, bytes + size);
        return add("bufferViews", {{"buffer", 0}, {"byteOffset", offset}, {"byteLength", size}});
    }

    // Index of a new accessor. `type`: "SCALAR", "VEC2", "VEC3", "VEC4" or "MAT4".
    template <class T> int accessor(const std::string& type, const std::vector<T>& values, bool normalized = false) {
        const std::size_t components = type == "SCALAR" ? 1
                                       : type == "MAT4" ? 16
                                                        : static_cast<std::size_t>(type[3] - '0');
        maze::Json j = {{"bufferView", view(values.data(), values.size() * sizeof(T))},
                        {"componentType", component_type<T>()},
                        {"type", type},
                        {"count", values.size() / components}};
        if (normalized) j["normalized"] = true;
        return add("accessors", std::move(j));
    }

    // Appends to a list at the top of the file and returns the index.
    int add(const char* list, maze::Json value) {
        json[list].push_back(std::move(value));
        return static_cast<int>(json[list].size()) - 1;
    }
    // A mesh with one part, and a node that shows it. Returns the node.
    int mesh(maze::Json attributes, int indices = -1, maze::Json more = maze::Json::object()) {
        more["attributes"] = std::move(attributes);
        if (indices >= 0) more["indices"] = indices;
        const int index = add("meshes", {{"primitives", maze::Json::array({std::move(more)})}});
        return add("nodes", {{"mesh", index}});
    }

    std::vector<std::byte> glb() const { return pack(finished_json({}).dump(), bin); }
    // The JSON of a .gltf file whose data is in the file `buffer_name` with the content of `bin`.
    std::string gltf(const std::string& buffer_name) const { return finished_json(buffer_name).dump(); }

    // Any text and data as a .glb file, also wrong ones.
    static std::vector<std::byte> pack(std::string text, std::vector<std::byte> data) {
        text.resize((text.size() + 3) / 4 * 4, ' ');
        data.resize((data.size() + 3) / 4 * 4);
        std::vector<std::byte> out;
        const auto number = [&out](std::uint32_t v) {
            std::byte bytes[4];
            std::memcpy(bytes, &v, 4);
            out.insert(out.end(), bytes, bytes + 4);
        };
        number(0x46546C67);  // "glTF"
        number(2);
        number(static_cast<std::uint32_t>(12 + 8 + text.size() + (data.empty() ? 0 : 8 + data.size())));
        number(static_cast<std::uint32_t>(text.size()));
        number(0x4E4F534A);  // "JSON"
        const auto* bytes = reinterpret_cast<const std::byte*>(text.data());
        out.insert(out.end(), bytes, bytes + text.size());
        if (!data.empty()) {
            number(static_cast<std::uint32_t>(data.size()));
            number(0x004E4942);  // "BIN"
            out.insert(out.end(), data.begin(), data.end());
        }
        return out;
    }

private:
    maze::Json finished_json(const std::string& buffer_name) const {
        maze::Json j = json;
        if (!bin.empty() && !j.contains("buffers")) {
            j["buffers"] = maze::Json::array({{{"byteLength", bin.size()}}});
            if (!buffer_name.empty()) j["buffers"][0]["uri"] = buffer_name;
        }
        return j;
    }
    template <class T> static int component_type() {
        if constexpr (std::is_same_v<T, std::int8_t>) return 5120;
        if constexpr (std::is_same_v<T, std::uint8_t>) return 5121;
        if constexpr (std::is_same_v<T, std::int16_t>) return 5122;
        if constexpr (std::is_same_v<T, std::uint16_t>) return 5123;
        if constexpr (std::is_same_v<T, std::uint32_t>) return 5125;
        static_assert(sizeof(T) <= 4 && std::is_arithmetic_v<T>);
        return 5126;
    }
};

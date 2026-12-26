// Lists what the engine reads from glTF files. The names of nodes and animations are what components refer to.
#include <chrono>
#include <cstdio>
#include <format>
#include <iterator>
#include <string>

#include "maze/model/model.hpp"
#include "maze/platform/files.hpp"

using namespace maze;

namespace {

template <class... A> void print(std::format_string<A...> f, A&&... a) {
    std::fputs((std::format(f, std::forward<A>(a)...) + "\n").c_str(), stdout);
}
std::string text(Vec3 v) { return std::format("[{:.4g}, {:.4g}, {:.4g}]", v.x, v.y, v.z); }

std::string text(const ImageRef& image, const char* name) {
    if (image.empty()) return {};
    return std::format(", {} {}x{} (UV set {})", name, image.embedded->width, image.embedded->height, image.uv_set);
}

void show(const ModelData& model) {
    print("  size {}, centre {}", text(model.bounds.half_size() * 2.0f), text(model.bounds.center()));
    for (std::size_t i = 0; i < model.nodes.size(); ++i) {
        const ModelNode& node = model.nodes[i];
        std::string line = std::format("  node {} '{}'", i, node.name);
        if (node.parent >= 0) line += std::format(", parent {}", node.parent);
        if (node.mesh >= 0) line += std::format(", mesh {}", node.mesh);
        if (node.skin >= 0) line += std::format(", skin {}", node.skin);
        print("{}", line);
    }
    for (std::size_t i = 0; i < model.meshes.size(); ++i) {
        print("  mesh {} '{}'", i, model.meshes[i].name);
        for (const MeshPart& part : model.meshes[i].parts) {
            std::string lods;
            for (const MeshLod& lod : part.lods)
                lods += std::format(" {} ({:.3g} m)", lod.index_count / 3, lod.error);
            print("    material {}, {} vertices{}, triangles (error):{}", part.material, part.vertices.size(),
                  part.skin.empty() ? "" : " with joints", lods);
        }
    }
    for (std::size_t i = 0; i < model.materials.size(); ++i) {
        const MaterialData& m = model.materials[i];
        print("  material {} '{}': metallic {:.3g}, roughness {:.3g}{}{}{}{}{}", i, model.material_names[i], m.metallic,
              m.roughness, text(m.base_color_image, "base colour"), text(m.metallic_roughness_image, "metal"),
              text(m.normal_image, "normal"), text(m.occlusion_image, "occlusion"), text(m.emissive_image, "emissive"));
    }
    for (const Skin& skin : model.skins)
        print("  skin '{}': {} joints", skin.name, skin.joints.size());
    for (const ModelAnimation& animation : model.animations)
        print("  animation '{}': {:.3f} seconds, {} channels", animation.name, animation.duration,
              animation.channels.size());
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fputs("usage: maze_model_info <file.glb or file.gltf>...\n", stderr);
        return 2;
    }
    int failed = 0;
    for (int i = 1; i < argc; ++i) {
        AssetSource source;
        source.full_path = argv[i];
        source.read_relative = [&source](std::string_view file) {
            return read_bytes(source.full_path.parent_path() / file);
        };
        print("{}", argv[i]);
        Result<Bytes> data = read_bytes(source.full_path);
        if (data) source.data = std::move(data).value();
        const auto start = std::chrono::steady_clock::now();
        const Result<ModelData> model = data ? parse_model(source) : Error{data.error()};
        const std::chrono::duration<double, std::milli> time = std::chrono::steady_clock::now() - start;
        if (!model) {
            print("  error: {}", model.error());
            failed = 1;
            continue;
        }
        show(model.value());
        print("  read in {:.1f} ms", time.count());
    }
    return failed;
}

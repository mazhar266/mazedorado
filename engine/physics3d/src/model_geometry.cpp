#include "maze/assets/asset_manager.hpp"
#include "maze/model/model.hpp"
#include "shapes.hpp"

namespace maze {

std::uint32_t geometry_version(AssetManager& assets, AssetId model) {
    const AssetHandle<ModelData> handle = assets.load<ModelData>(model);
    return handle ? handle.version() + 1 : 0;
}

bool load_geometry(AssetManager& assets, AssetId id, std::string_view node, Geometry& out) {
    const AssetHandle<ModelData> model = assets.load<ModelData>(id);
    if (!model) return false;
    const int top = node.empty() ? -1 : model->find_node(node);
    out.node_missing = !node.empty() && top < 0;
    if (out.node_missing) return true;

    std::vector<Pose> rest;
    rest.reserve(model->nodes.size());
    for (const ModelNode& n : model->nodes)
        rest.push_back(n.local);
    const std::vector<Mat4> matrices = node_matrices(*model, rest);

    std::vector<bool> wanted(model->nodes.size(), top < 0);
    for (std::size_t i = 0; i < model->nodes.size(); ++i) {
        const ModelNode& n = model->nodes[i];
        if (static_cast<int>(i) == top || (n.parent >= 0 && wanted[static_cast<std::size_t>(n.parent)]))
            wanted[i] = true;  // parents come first
        if (!wanted[i] || n.mesh < 0) continue;

        std::vector<Mat4> joints;  // as in the picture: a mesh with a skin follows its joints, not its node
        if (n.skin >= 0) {
            const Skin& skin = model->skins[static_cast<std::size_t>(n.skin)];
            for (std::size_t k = 0; k < skin.joints.size(); ++k)
                joints.push_back(matrices[static_cast<std::size_t>(skin.joints[k])] * skin.inverse_bind[k]);
        }
        const Mat4& m = matrices[i];
        const Vec3 x = m.column(0).xyz(), y = m.column(1).xyz(), z = m.column(2).xyz();
        const bool mirrored = joints.empty() && dot(cross(x, y), z) < 0.0f;
        for (const MeshPart& part : model->meshes[static_cast<std::size_t>(n.mesh)].parts) {
            const auto first = static_cast<std::uint32_t>(out.points.size());
            for (std::size_t v = 0; v < part.vertices.size(); ++v) {
                const Vec3 p = part.vertices[v].position;
                if (joints.empty() || v >= part.skin.size()) {
                    out.points.push_back(transform_point(m, p));
                    continue;
                }
                Vec3 sum;
                for (std::size_t k = 0; k < 4; ++k) {
                    const float weight = part.skin[v].weights[k];
                    const std::size_t joint = part.skin[v].joints[k];
                    if (weight != 0.0f && joint < joints.size()) sum += transform_point(joints[joint], p) * weight;
                }
                out.points.push_back(sum);
            }
            if (part.lods.empty()) continue;
            const std::size_t begin = part.lods.front().first_index;
            const std::size_t end = std::min(begin + part.lods.front().index_count, part.indices.size());
            for (std::size_t k = begin; k + 2 < end; k += 3) {
                out.indices.push_back(first + part.indices[k]);
                out.indices.push_back(first + part.indices[k + (mirrored ? 2 : 1)]);
                out.indices.push_back(first + part.indices[k + (mirrored ? 1 : 2)]);
            }
        }
    }
    return true;
}

}  // namespace maze

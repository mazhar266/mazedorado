#pragma once
// Small pictures of models, materials and images, and what a camera of the scene shows. For 3D projects.
//
// The panels ask for a picture while they are built, and show it at once: render() fills it before the panels are drawn.
#include <memory>
#include <string>

#include "maze/assets/asset_manager.hpp"
#include "maze/core/math3d.hpp"
#include "maze/core/result.hpp"

namespace maze {
class Engine;
class Texture;
}  // namespace maze

namespace maze::editor {

struct PreviewSubject {
    AssetId asset = {};  // a model or a material
    float yaw = 30.0f;
    float pitch = -15.0f;
    float zoom = 1.0f;
    std::string animation = {};  // empty: rest pose
    float time = 0.0f;
    bool operator==(const PreviewSubject&) const = default;
};

class Previews3D {
public:
    static std::unique_ptr<Previews3D> create(Engine& engine);
    virtual ~Previews3D() = default;

    static bool has_thumbnail(const std::string& type) {
        return type == "model" || type == "material" || type == "image";
    }
    // Made once, and again after a reload. nullptr until it is ready.
    virtual const Texture* thumbnail(const AssetInfo& info) = 0;
    // The one large picture of this frame. nullptr if there is none for the asset.
    virtual const Texture* show(const PreviewSubject& subject, int width, int height) = 0;
    // The open scene from `view`, whose viewport is the size of the picture.
    virtual const Texture* camera(const View3D& view) = 0;

    virtual void render() = 0;  // in the overlay of the engine, before the panels
};

}  // namespace maze::editor

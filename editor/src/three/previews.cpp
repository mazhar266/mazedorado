#include "three/previews.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <optional>
#include <utility>

#include "maze/animation3d/animation_system.hpp"
#include "maze/core/log.hpp"
#include "maze/ecs/components.hpp"
#include "maze/ecs/registry.hpp"
#include "maze/model/model.hpp"
#include "maze/render3d/components.hpp"
#include "maze/render3d/gpu_renderer_2d.hpp"
#include "maze/render3d/scene_renderer.hpp"
#include "maze/runtime/engine.hpp"

namespace maze::editor {

namespace {

constexpr int kThumbnail = 128;
constexpr int kSettle = 3;  // pictures that are drawn after everything is loaded; the renderer uploads in the first

RenderSettings3D plain(Quality3D quality) {
    RenderSettings3D settings = RenderSettings3D::preset(quality);
    settings.anti_aliasing = AntiAliasing3D::Fast;  // several cameras take turns, so there is no last picture to mix in
    settings.render_scale = 1.0f;
    return settings;
}

float encode(float linear) {
    linear = std::clamp(linear, 0.0f, 1.0f);
    return linear <= 0.0031308f ? linear * 12.92f : 1.055f * std::pow(linear, 1.0f / 2.4f) - 0.055f;
}

// At most kThumbnail pixels wide and high. Enough for a list: each pixel is one of the picture.
Image small_picture(const ImageData& data) {
    const int larger = std::max({data.width, data.height, 1});
    const float step = std::max(1.0f, static_cast<float>(larger) / kThumbnail);
    Image image;
    image.width = std::max(1, static_cast<int>(static_cast<float>(data.width) / step));
    image.height = std::max(1, static_cast<int>(static_cast<float>(data.height) / step));
    for (int y = 0; y < image.height; ++y)
        for (int x = 0; x < image.width; ++x) {
            const auto from =
                static_cast<std::size_t>(static_cast<float>(y) * step) * static_cast<std::size_t>(data.width) +
                static_cast<std::size_t>(static_cast<float>(x) * step);
            for (std::size_t c = 0; c < 4; ++c) {
                std::uint8_t value = 255;
                if (data.is_float) {
                    float number = 1.0f;
                    std::memcpy(&number, data.pixels.data() + (from * 4 + c) * sizeof number, sizeof number);
                    if (c < 3) value = static_cast<std::uint8_t>(encode(number / (1.0f + number)) * 255.0f + 0.5f);
                } else if (c < 3 || data.usage == ImageUsage::Color) {
                    value = static_cast<std::uint8_t>(data.pixels[from * 4 + c]);
                }
                image.rgba.push_back(value);
            }
        }
    return image;
}

class Previews final : public Previews3D {
public:
    explicit Previews(Engine& engine)
        : engine_(engine), renderer_(engine.renderer()),
          animations_(studio_, engine.assets(), engine.jobs(), [](const Registry& registry, Entity e) {
              const auto* mesh = registry.try_get<MeshRenderer>(e);
              using Shown = AnimationSystem3D::ShownModel;
              return mesh && mesh->shape == MeshShape::Model ? Shown(mesh->model, mesh->offset) : Shown();
          }) {
        const Entity sun = studio_.create();
        studio_.add(sun, Transform{{}, {-40.0f, 35.0f, 0.0f}, {1, 1, 1}});
        studio_.add(sun, DirectionalLight{}).cast_shadows = false;
        const Entity sky = studio_.create();
        Environment& environment = studio_.add(sky, Environment{});
        environment.sky_color = {126, 142, 165, 255};
        environment.horizon_color = {84, 92, 106, 255};
        environment.ground_color = {44, 47, 54, 255};
        subject_ = studio_.create();
        studio_.add(subject_, Transform{});
        studio_.add(subject_, MeshRenderer{});
    }

    const Texture* thumbnail(const AssetInfo& info) override {
        if (!has_thumbnail(info.type)) return nullptr;
        Thumbnail& picture = thumbnails_[info.id.index()];
        picture.used = true;
        picture.asset = info.id;
        AssetManager& assets = engine_.assets();
        if (info.type == "image") {
            picture.image = assets.load<ImageData>(info.id);
            if (picture.image && picture.data != picture.image.share()) {
                picture.data = picture.image.share();
                // Kept until the next frame: the panels may show the old one already.
                old_.push_back(std::move(picture.texture));
                Result<std::unique_ptr<Texture>> made =
                    renderer_.create_texture(small_picture(*picture.image), TextureFilter::Linear);
                if (made) picture.texture = std::move(made).value();
            }
            return picture.texture.get();
        }
        return picture.ready && picture.target ? &picture.target->texture() : nullptr;
    }

    const Texture* show(const PreviewSubject& subject, int width, int height) override {
        const AssetInfo* info = engine_.assets().info(subject.asset);
        if (!info || (info->type != "model" && info->type != "material")) return nullptr;
        if (!fit(large_, large_size_, width, height)) return nullptr;
        shown_ = subject;
        return &large_->texture();
    }

    const Texture* camera(const View3D& view) override {
        if (!fit(camera_, camera_size_, static_cast<int>(view.viewport.x), static_cast<int>(view.viewport.y)))
            return nullptr;
        view_ = view;
        return &camera_->texture();
    }

    void render() override {
        old_.clear();
        old_targets_.clear();
        if (!graphics_working(renderer_)) return;
        if (const std::optional<View3D> view = std::exchange(view_, std::nullopt);
            view && ready(scene_renderer_, Quality3D::Medium)) {
            renderer_.set_target(camera_.get());
            renderer_.clear(engine_.project().clear_color);
            scene_renderer_->draw(engine_.registry(), *view, 1.0f, renderer_);
        }
        if (const std::optional<PreviewSubject> subject = std::exchange(shown_, std::nullopt))
            draw(*subject, *large_, large_size_);
        // One in each frame, so that a long list does not stop the editor.
        for (auto& [index, picture] : thumbnails_) {
            if (!std::exchange(picture.used, false) || !needs_drawing(picture)) continue;
            draw({.asset = picture.asset}, *picture.target, {kThumbnail, kThumbnail});
            break;
        }
        renderer_.set_target(nullptr);
    }

private:
    struct Thumbnail {
        AssetId asset;
        AssetHandle<ImageData> image;
        AssetHandle<ModelData> model;
        AssetHandle<MaterialData> material;
        std::unique_ptr<Texture> texture;  // of images
        std::unique_ptr<RenderTarget> target;  // of the others
        std::shared_ptr<const void> data;  // that is shown: another object after a reload
        int drawn = 0;
        bool ready = false;
        bool used = false;
    };

    // False while something is loading, and when the picture is good.
    bool needs_drawing(Thumbnail& picture) {
        AssetManager& assets = engine_.assets();
        const AssetInfo* info = assets.info(picture.asset);
        if (!info || info->type == "image") return false;
        std::shared_ptr<const void> data;
        if (info->type == "model") {
            picture.model = assets.load<ModelData>(picture.asset);
            data = picture.model.share();
        } else {
            picture.material = assets.load<MaterialData>(picture.asset);
            data = picture.material.share();
        }
        if (!data || assets.pending() > 0) return false;
        if (data != picture.data) {
            picture.data = data;
            picture.drawn = 0;
        }
        if (picture.drawn >= kSettle) return false;
        std::pair<int, int> size;
        if (!picture.target && !fit(picture.target, size, kThumbnail, kThumbnail)) return false;
        picture.ready = ++picture.drawn >= kSettle || picture.ready;
        return true;
    }

    bool fit(std::unique_ptr<RenderTarget>& target, std::pair<int, int>& size, int width, int height) {
        width = std::clamp(width, 1, 4096);
        height = std::clamp(height, 1, 4096);
        if (target && size == std::pair{width, height}) return true;
        Result<std::unique_ptr<RenderTarget>> made = renderer_.create_target(width, height);
        if (!made) return false;
        old_targets_.push_back(std::move(target));
        target = std::move(made).value();
        size = {width, height};
        return true;
    }

    bool ready(std::unique_ptr<SceneRenderer3D>& renderer, Quality3D quality) {
        if (renderer) return true;
        if (failed_) return false;
        gpu::Device& device = static_cast<GpuRenderer2D*>(renderer_.native())->device();
        Result<std::unique_ptr<SceneRenderer3D>> made = SceneRenderer3D::create(
            device, engine_.assets(), engine_.jobs(),
            [this, studio = &renderer == &studio_renderer_](Entity e, float alpha) {
                return studio ? animations_.node_matrices(e, alpha) : std::span<const Mat4>{};
            },
            plain(quality));
        if (!made) {
            failed_ = true;
            log::error("there are no previews: {}", made.error());
            return false;
        }
        renderer = std::move(made).value();
        return true;
    }

    void draw(const PreviewSubject& subject, RenderTarget& target, std::pair<int, int> size) {
        if (!ready(studio_renderer_, Quality3D::Low)) return;
        AssetManager& assets = engine_.assets();
        const AssetInfo* info = assets.info(subject.asset);
        if (!info) return;
        MeshRenderer mesh;
        Aabb bounds{{-0.5f, -0.5f, -0.5f}, {0.5f, 0.5f, 0.5f}};
        if (info->type == "model") {
            mesh.model = subject.asset;
            if (const AssetHandle<ModelData> model = assets.load<ModelData>(subject.asset);
                model && !model->bounds.empty())
                bounds = model->bounds;
        } else {
            mesh.shape = MeshShape::Sphere;
            mesh.materials = {subject.asset};
        }
        studio_.get<MeshRenderer>(subject_) = mesh;
        if (subject.animation.empty()) {
            studio_.remove<Animator>(subject_);
        } else {
            if (!studio_.has<Animator>(subject_) || studio_.get<Animator>(subject_).animation != subject.animation) {
                Animator& animator = studio_.add(subject_, Animator{});
                animator.animation = subject.animation;
                animator.playing = false;
                animator.blend_seconds = 0.0f;
                animations_.step(0.0f);  // notices the new animation
            }
            studio_.get<Animator>(subject_).time = subject.time;
            animations_.step(0.0f);
        }
        const Quat turn = Quat::from_euler({subject.pitch, subject.yaw, 0.0f});
        const float radius = std::max(length(bounds.half_size()), 1e-3f);
        const float distance = radius / std::sin(to_radians(20.0f)) * 1.02f / std::max(subject.zoom, 0.01f);
        const Vec3 from = bounds.center() - rotate(turn, {0, 0, -1}) * distance;
        const Vec2 pixels{static_cast<float>(size.first), static_cast<float>(size.second)};
        const View3D view = View3D::perspective({from, turn, {1, 1, 1}}, 40.0f, distance * 0.01f, pixels);
        renderer_.set_target(&target);
        renderer_.clear({40, 43, 50, 255});
        studio_renderer_->draw(studio_, view, 1.0f, renderer_);
    }

    Engine& engine_;
    Renderer2D& renderer_;
    Registry studio_;
    Entity subject_;
    AnimationSystem3D animations_;
    std::unique_ptr<SceneRenderer3D> scene_renderer_;
    std::unique_ptr<SceneRenderer3D> studio_renderer_;
    bool failed_ = false;

    std::map<std::uint32_t, Thumbnail> thumbnails_;
    std::unique_ptr<RenderTarget> large_, camera_;
    std::pair<int, int> large_size_, camera_size_;
    std::optional<PreviewSubject> shown_;
    std::optional<View3D> view_;
    std::vector<std::unique_ptr<Texture>> old_;
    std::vector<std::unique_ptr<RenderTarget>> old_targets_;
};

}  // namespace

std::unique_ptr<Previews3D> Previews3D::create(Engine& engine) { return std::make_unique<Previews>(engine); }

}  // namespace maze::editor

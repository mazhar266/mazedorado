#pragma once
// A small game world without window: every engine service a script can reach, in a new project folder.
#include <doctest/doctest.h>

#include <filesystem>
#include <memory>
#include <string>

#include "maze/assets/asset_manager.hpp"
#include "maze/audio/audio.hpp"
#include "maze/core/jobs.hpp"
#include "maze/ecs/component_registry.hpp"
#include "maze/ecs/components.hpp"
#include "maze/physics2d/physics_world.hpp"
#include "maze/platform/input.hpp"
#include "maze/platform/save_store.hpp"
#include "maze/render2d/components.hpp"
#include "maze/render2d/renderer.hpp"
#include "maze/scene/scene_manager.hpp"
#include "maze/script/script_system.hpp"

namespace maze::test {

struct NullTexture : Texture {
    int width() const override { return 64; }
    int height() const override { return 64; }
    void* native() const override { return nullptr; }
};

struct NullRenderer : Renderer2D {
    Result<std::unique_ptr<Texture>> create_texture(const Image&, TextureFilter) override {
        return std::unique_ptr<Texture>(new NullTexture);
    }
    Result<std::unique_ptr<RenderTarget>> create_target(int, int) override { return Error{"no targets"}; }
    Result<std::unique_ptr<Font>> create_font(std::vector<std::byte>) override { return std::make_unique<Font>(); }
    void begin_frame(Color) override {}
    void set_target(RenderTarget*) override {}
    void clear(Color) override {}
    void set_view(const CameraView&) override {}
    void set_screen_space() override {}
    void begin_overlay() override {}
    void flush() override {}
    void present() override {}
    void draw_sprite(const SpriteDraw&) override {}
    void draw_text(const TextDraw&) override {}
    void fill_rect(const Rect&, float, Color) override {}
    void outline_rect(const Rect&, float, Color) override {}
    void fill_circle(Vec2, float, Color) override {}
    void outline_circle(Vec2, float, Color) override {}
    void draw_line(Vec2, Vec2, Color) override {}
    Vec2 measure_text(const Font&, std::string_view, float, float) override { return {}; }
    Vec2 virtual_size() const override { return {640.0f, 360.0f}; }
    Rect screen_rect_in_window() const override { return {0.0f, 0.0f, 640.0f, 360.0f}; }
    RenderStats& stats() override { return stats_; }
    Result<Image> read_pixels() override { return Error{"no pixels"}; }
    void* native() const override { return nullptr; }
    RenderStats stats_;
};

class World {
public:
    explicit World(ScriptConfig config = {});
    ~World();

    // Writes a file of the project and adds it to the manifest.
    void asset(const std::string& id, const std::string& type, const std::string& file, const std::string& text);
    void script(const std::string& id, const std::string& text) { asset(id, "script", id + ".lua", text); }
    void prefab(const std::string& id, const std::string& text) { asset(id, "prefab", id + ".json", text); }
    void write(const std::string& file, const std::string& text) const;

    // An entity with a script, given as Lua source; its asset ID is scripts/<name>.
    Entity actor(const std::string& name, const std::string& lua, const Json& properties = Json::object());

    // Adds a component and lets `set` change its defaults.
    template <class T, class F> void add(Entity e, F&& set) {
        T component;
        set(component);
        registry.add<T>(e, std::move(component));
    }

    // Runs Lua code at once. Returns "" or the error.
    std::string error_of(const std::string& lua);
    void lua(const std::string& code) { CHECK_EQ(error_of(code), ""); }
    void fails(const std::string& code, const std::string& expected);   // the error contains `expected`

    void step(int count = 1);   // in the order of docs/architecture.md
    std::string last_error() const;
    std::uint64_t error_count() const { return scripts->error_count(); }

    std::filesystem::path dir;
    JobSystem jobs{1};
    EventBus events;
    NullRenderer renderer;
    AssetManager assets{jobs, events};
    ComponentRegistry components;
    std::unique_ptr<AudioSystem> audio;
    std::unique_ptr<SceneManager> scenes;
    std::unique_ptr<PhysicsWorld> physics;
    Input input;
    std::unique_ptr<SaveStore> saves;
    RuntimeState state;
    std::unique_ptr<ScriptSystem> scripts;
    Registry& registry;

private:
    int next_chunk_ = 0;
};

}  // namespace maze::test

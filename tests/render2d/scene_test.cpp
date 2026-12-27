#include "fixture.hpp"

#include "maze/ecs/component_registry.hpp"
#include "maze/render2d/animation.hpp"
#include "maze/render2d/scene_renderer.hpp"

using namespace test;

namespace {

struct Scene {
    Screen screen;
    Project project;
    Registry registry;
    CameraView view{{32.0f, 32.0f}, 1.0f, 0.0f, {64.0f, 64.0f}};
    std::vector<std::shared_ptr<const AssetSlot>> keep;

    explicit Scene(const std::string& name) : project(name, *screen.renderer) {
        project.add_image("red", "red.png", blank(8, 8, kRed));
        project.add_image("green", "green.png", blank(8, 8, kGreen));
        project.add_image("sheet", "sheet.png", quarters(16));
        project.add_text("walk", "animation", "walk.json", R"({"version":1,"frame_size":[8,8],"columns":2,"clips":{
            "loop":{"frames":[0,1,2],"fps":10},"once":{"frames":[3,2],"fps":10,"loop":false}}})");
        REQUIRE(write_bytes(project.root / "font.ttf",
                            read_bytes(std::string(MAZE_TEST_DATA_DIR) + "/ProggyClean.ttf").value())
                    .ok());
        project.add("font", "font", "font.ttf");
        project.open();
        for (const char* id : {"red", "green", "sheet", "walk", "font"})
            keep.push_back(project.assets->preload(AssetId(id)));
        project.assets->wait_all();
    }
    Entity sprite(const char* texture, Vec2 position, int layer = 0, float z = 0.0f) {
        const Entity e = spawn(registry, position);
        registry.get<Transform>(e).position.z = z;
        Sprite& s = registry.add<Sprite>(e);
        s.texture = AssetId(texture);
        s.layer = layer;
        return e;
    }
    void draw(float alpha = 1.0f) {
        screen->begin_frame(kBlack);
        render_scene(*screen.renderer, *project.assets, registry, view, alpha);
        screen->flush();
    }
    Color at(int x, int y) { return pixel(screen.shot(), x, y); }
};

}  // namespace

TEST_CASE("scene: draw order is layer, then z, then entity") {
    Scene s("order");
    const Entity a = s.sprite("red", {32.0f, 32.0f});
    const Entity b = s.sprite("green", {32.0f, 32.0f});
    s.draw();
    CHECK(s.at(32, 32) == kGreen);                   // the later entity
    s.registry.get<Transform>(a).position.z = 1.0f;
    s.draw();
    CHECK(s.at(32, 32) == kRed);
    s.registry.get<Sprite>(b).layer = 1;
    s.draw();
    CHECK(s.at(32, 32) == kGreen);
    s.registry.get<Sprite>(a).space = Space::Screen; // screen space is above the world
    s.draw();
    CHECK(s.at(32, 32) == kRed);
    s.registry.get<Sprite>(a).visible = false;
    s.draw();
    CHECK(s.at(32, 32) == kGreen);
    // The order does not change from frame to frame for equal keys.
    for (int i = 0; i < 40; ++i)
        s.sprite(i % 2 ? "red" : "green", {10.0f, 10.0f});
    for (int i = 0; i < 3; ++i) {
        s.draw();
        CHECK(s.at(10, 10) == kRed);
    }
}

TEST_CASE("scene: what is outside the view is not drawn") {
    Scene s("culling");
    for (int y = 0; y < 100; ++y) {
        for (int x = 0; x < 100; ++x)
            s.sprite("red", {static_cast<float>(x) * 16.0f, static_cast<float>(y) * 16.0f});
    }
    s.view.center = {800.0f, 800.0f};
    s.draw();
    const RenderStats stats = s.screen->stats();
    CHECK(stats.sprites >= 16);
    CHECK(stats.sprites <= 36);
    CHECK(stats.sprites + stats.culled == 10000);
    CHECK(stats.draw_calls == 1);
    // All of them, when the view is large enough: still one call.
    s.view.zoom = 0.03f;
    s.draw();
    CHECK(s.screen->stats().sprites == 10000);
    CHECK(s.screen->stats().culled == 0);
    CHECK(s.screen->stats().draw_calls == 1);
}

TEST_CASE("scene: a turned sprite at the edge is still drawn") {
    Scene s("edge");
    const Entity e = s.sprite("red", {-14.0f, 32.0f});
    s.registry.get<Sprite>(e).size = {40.0f, 2.0f};
    s.registry.get<Transform>(e).rotation.z = 90.0f;
    s.draw();
    CHECK(s.screen->stats().culled == 1);
    s.registry.get<Transform>(e).rotation.z = 0.0f;
    s.draw();
    CHECK(s.screen->stats().culled == 0);
    CHECK(s.at(3, 32) == kRed);
}

TEST_CASE("scene: scale, screen space and interpolation") {
    Scene s("space");
    const Entity e = s.sprite("sheet", {32.0f, 32.0f});
    s.registry.get<Transform>(e).scale = {-2.0f, 1.0f, 1.0f};          // mirrored
    s.draw();
    CHECK(s.at(17, 25) == kGreen);
    CHECK(s.at(46, 25) == kRed);
    CHECK(entity_bounds(*s.project.assets, s.registry, e) == Rect{16.0f, 24.0f, 32.0f, 16.0f});

    s.registry.get<Transform>(e).scale = {1.0f, 1.0f, 1.0f};
    s.registry.get<Sprite>(e).space = Space::Screen;
    s.view.center = {5000.0f, 0.0f};
    s.draw();
    CHECK(s.at(25, 25) == kRed);

    s.view.center = {32.0f, 32.0f};
    s.registry.get<Sprite>(e).space = Space::World;
    s.registry.get<Sprite>(e).texture = AssetId("red");
    store_previous_transforms(s.registry);
    s.registry.get<Transform>(e).position.x = 52.0f;
    s.draw(0.5f);                                                       // half way: 38..46
    CHECK(s.at(38, 32) == kRed);
    CHECK(s.at(45, 32) == kRed);
    CHECK(s.at(37, 32) == kBlack);
    CHECK(s.at(46, 32) == kBlack);
}

TEST_CASE("scene: anchors move what is on the screen when the screen is larger than planned") {
    Scene s("anchor");
    const auto draw = [&](Vec2 more) {
        s.screen->begin_frame(kBlack);
        render_scene(*s.screen.renderer, *s.project.assets, s.registry, s.view, 1.0f, nullptr, more);
        s.screen->flush();
    };
    const Entity e = s.sprite("red", {10.0f, 10.0f});
    Sprite& sprite = s.registry.get<Sprite>(e);
    sprite.anchor = {1.0f, 0.5f};
    draw({20.0f, 40.0f});
    CHECK(s.at(10, 10) == kRed);  // not for things in the world
    sprite.space = Space::Screen;
    draw({20.0f, 40.0f});
    CHECK(s.at(30, 30) == kRed);
    CHECK(s.at(10, 10) == kBlack);
    draw({});
    CHECK(s.at(10, 10) == kRed);
    s.registry.get<Transform>(e).position.x = -20.0f;  // seen only because it moved
    draw({40.0f, 0.0f});
    CHECK(s.at(20, 10) == kRed);

    s.registry.destroy(e);
    const Entity bar = spawn(s.registry, {10.0f, 10.0f});
    s.registry.add<Shape>(bar, Shape{.size = {8.0f, 8.0f}, .color = kGreen, .space = Space::Screen, .anchor = {0, 1}});
    draw({20.0f, 30.0f});
    CHECK(s.at(10, 40) == kGreen);
}

TEST_CASE("scene: shapes and text, and their bounds") {
    Scene s("shapes");
    const Entity bar = spawn(s.registry, {10.0f, 10.0f});
    Shape& shape = s.registry.add<Shape>(bar);
    shape.size = {20.0f, 4.0f};
    shape.pivot = {0.0f, 0.0f};
    shape.color = kRed;
    const Entity ball = spawn(s.registry, {40.0f, 40.0f});
    Shape& circle = s.registry.add<Shape>(ball);
    circle.shape = ShapeKind::Circle;
    circle.size = {16.0f, 99.0f};
    circle.color = kBlue;
    const Entity label = spawn(s.registry, {2.0f, 44.0f});
    Text& text = s.registry.add<Text>(label);
    text.text = "abc";
    text.font = AssetId("font");
    text.color = kGreen;
    s.draw();
    const Image image = s.screen.shot("scene");
    CHECK(count_pixels(image, kRed) == 80);
    CHECK(pixel(image, 10, 10) == kRed);
    CHECK(pixel(image, 40, 33) == kBlue);
    CHECK(pixel(image, 33, 33) == kBlack);
    CHECK(count_pixels(image, kGreen) > 5);
    AssetManager& assets = *s.project.assets;
    CHECK(entity_bounds(assets, s.registry, bar) == Rect{10.0f, 10.0f, 20.0f, 4.0f});
    CHECK(entity_bounds(assets, s.registry, ball) == Rect{32.0f, 32.0f, 16.0f, 16.0f});
    const Rect words = entity_bounds(assets, s.registry, label);
    CHECK(words.x == 2.0f);
    CHECK(words.w > 10.0f);
    CHECK(entity_bounds(assets, s.registry, spawn(s.registry, {})).empty());
    CHECK(entity_bounds(assets, s.registry, kNullEntity).empty());

    s.registry.get<Transform>(bar).rotation.z = 90.0f;                   // about the top left corner
    s.registry.get<Transform>(bar).position = {30.0f, 10.0f, 0.0f};
    CHECK(entity_bounds(assets, s.registry, bar) == Rect{26.0f, 10.0f, 4.0f, 20.0f});
    s.draw();
    CHECK(s.at(26, 10) == kRed);
    CHECK(s.at(29, 29) == kRed);
    s.registry.get<Shape>(bar).visible = false;
    CHECK(entity_bounds(assets, s.registry, bar).empty());
}

TEST_CASE("scene: assets that are missing or still loading are skipped") {
    Scene s("missing");
    s.sprite("nothing-here", {32.0f, 32.0f});
    s.sprite("", {32.0f, 32.0f});
    s.draw();
    CHECK(s.screen->stats().sprites == 0);
    // Reload replaces the picture behind the same ID.
    s.sprite("red", {32.0f, 32.0f});
    s.draw();
    CHECK(s.at(32, 32) == kRed);
    REQUIRE(write_png(blank(8, 8, kBlue), (s.project.root / "red.png").string()).ok());
    s.project.assets->reload(AssetId("red"));
    s.project.assets->wait_all();
    s.draw();
    CHECK(s.at(32, 32) == kBlue);
}

TEST_CASE("camera: follow, bounds, offset and zoom") {
    Registry registry;
    const Vec2 viewport{100.0f, 100.0f};
    CHECK(active_camera_view(registry, viewport, 1.0f).center == Vec2{50.0f, 50.0f});   // world = screen

    const Entity player = spawn(registry, {300.0f, 40.0f});
    registry.add<Name>(player).value = "player";
    const Entity e = spawn(registry, {0.0f, 0.0f});
    Camera& camera = registry.add<Camera>(e);
    camera.follow = "player";
    update_cameras(registry, viewport, 0.1f);
    CHECK(active_camera_view(registry, viewport, 1.0f).center == Vec2{300.0f, 40.0f});

    camera.bounds = {0.0f, 0.0f, 320.0f, 80.0f};
    update_cameras(registry, viewport, 0.1f);
    CameraView view = active_camera_view(registry, viewport, 1.0f);
    CHECK(view.center == Vec2{270.0f, 40.0f});               // higher than the bounds: centred
    camera.zoom = 2.0f;
    camera.offset = {3.0f, 0.0f};
    update_cameras(registry, viewport, 0.1f);
    view = active_camera_view(registry, viewport, 1.0f);
    CHECK(view.center == Vec2{298.0f, 40.0f});
    CHECK(view.zoom == 2.0f);

    camera.bounds = {};
    camera.offset = {};
    camera.smoothing = 0.5f;
    registry.get<Transform>(e).position = {0.0f, 40.0f, 0.0f};
    for (int i = 0; i < 30; ++i)
        update_cameras(registry, viewport, 0.5f / 30.0f);
    CHECK(registry.get<Transform>(e).position.x == doctest::Approx(300.0f * (1.0f - std::exp(-1.0f))).epsilon(0.001));

    // Without smoothing the camera has the same in-between position as its target.
    camera.smoothing = 0.0f;
    camera.zoom = 1.0f;
    store_previous_transforms(registry);
    registry.get<Transform>(player).position.x = 320.0f;
    update_cameras(registry, viewport, 0.1f);
    CHECK(active_camera_view(registry, viewport, 0.5f).center.x == doctest::Approx(310.0f));

    // The first active camera counts.
    const Entity second = spawn(registry, {7.0f, 7.0f});
    registry.add<Camera>(second);
    CHECK(active_camera_view(registry, viewport, 1.0f).center.x == 320.0f);
    registry.get<Camera>(e).active = false;
    CHECK(active_camera_view(registry, viewport, 1.0f).center == Vec2{7.0f, 7.0f});
}

TEST_CASE("animation: clips, looping, ends and changes") {
    Scene s("animation");
    const Entity e = s.sprite("sheet", {32.0f, 32.0f});
    SpriteAnimation& a = s.registry.add<SpriteAnimation>(e);
    a.animation = AssetId("walk");
    a.clip = "loop";
    const auto frame = [&] {
        const Rect r = s.registry.get<Sprite>(e).region;
        return static_cast<int>(r.x / 8.0f + r.y / 8.0f * 2.0f);
    };
    const float dt = 1.0f / 60.0f;
    std::vector<int> seen;
    for (int i = 0; i < 24; ++i) {
        CHECK(update_animations(s.registry, *s.project.assets, dt).empty());
        seen.push_back(frame());
    }
    std::vector<int> expected;
    for (int i = 0; i < 24; ++i)
        expected.push_back(i / 6 % 3);
    CHECK(seen == expected);
    CHECK(s.registry.get<Sprite>(e).region.w == 8.0f);

    a.clip = "once";
    int ended = 0;
    for (int i = 0; i < 30; ++i) {
        const auto finished = update_animations(s.registry, *s.project.assets, dt);
        if (i == 0) CHECK(frame() == 3);
        if (!finished.empty()) {
            ++ended;
            CHECK(finished[0].entity == e);
            CHECK(finished[0].clip == "once");
            CHECK(i >= 11);
            CHECK(i <= 13);
        }
    }
    CHECK(ended == 1);
    CHECK(frame() == 2);                       // the last frame stays

    a.clip = "loop";
    a.playing = false;
    for (int i = 0; i < 30; ++i)
        update_animations(s.registry, *s.project.assets, dt);
    CHECK(frame() == 0);
    a.playing = true;
    a.speed = 2.0f;
    for (int i = 0; i < 4; ++i)
        update_animations(s.registry, *s.project.assets, dt);
    CHECK(frame() == 1);
    a.clip = "unknown";
    update_animations(s.registry, *s.project.assets, dt);
    CHECK(frame() == 1);
}

TEST_CASE("animation files: errors") {
    const auto read = [](const char* text) { return AnimationSet::from_json(Json::parse(text)); };
    CHECK(read(R"({"version":1,"frame_size":[8,8],"clips":{"a":{"frames":[0]}}})").ok());
    CHECK_FALSE(read(R"({"frame_size":[8,8],"clips":{}})").ok());
    CHECK_FALSE(read(R"({"version":1,"clips":{}})").ok());
    CHECK_FALSE(read(R"({"version":1,"frame_size":[0,8],"clips":{}})").ok());
    CHECK_FALSE(read(R"({"version":1,"frame_size":[8,8],"columns":0,"clips":{}})").ok());
    CHECK_FALSE(read(R"({"version":1,"frame_size":[8,8],"clips":{"a":{"frames":[]}}})").ok());
    CHECK_FALSE(read(R"({"version":1,"frame_size":[8,8],"clips":{"a":{"frames":[-1]}}})").ok());
    CHECK_FALSE(read(R"({"version":1,"frame_size":[8,8],"clips":{"a":{"frames":[0],"fps":0}}})").ok());
    CHECK_FALSE(read(R"({"version":1,"frame_size":[8,8],"clips":{"a":{"frames":[0],"looop":true}}})").ok());
    CHECK_FALSE(read(R"({"version":1,"frame_size":"big","clips":{}})").ok());
    CHECK_FALSE(read("[]").ok());
}

TEST_CASE("components: names and defaults as documented") {
    ComponentRegistry components;
    register_render_components(components);
    Registry registry;
    const Entity e = registry.create();
    for (const char* name : {"Sprite", "SpriteAnimation", "Shape", "Text", "Camera", "Tilemap"}) {
        const ComponentInfo* info = components.find(name);
        REQUIRE(info);
        REQUIRE(components.apply(registry, e, *info, Json::object()).ok());
    }
    CHECK(components.save(registry, e, *components.find("Sprite")) == Json::parse(R"({"texture":"","region":[0,0,0,0],
        "size":[0,0],"pivot":[0.5,0.5],"color":[255,255,255,255],"flip_x":false,"flip_y":false,"layer":0,"visible":true,
        "space":"world"})"));
    CHECK(components.save(registry, e, *components.find("Camera")) ==
          Json::parse(R"({"active":true,"zoom":1,"follow":"",
        "smoothing":0,"offset":[0,0],"bounds":[0,0,0,0]})"));
    CHECK(components.save(registry, e, *components.find("Tilemap")) ==
          Json::parse(R"({"map":"","layer":0,"visible":true,
        "collision":true,"collision_layer":"default"})"));
    CHECK(components.save(registry, e, *components.find("SpriteAnimation")) ==
          Json::parse(R"({"animation":"","clip":"","speed":1,"playing":true})"));
    CHECK_FALSE(components.apply(registry, e, *components.find("Camera"), {{"zoom", 0}}).ok());
    CHECK(components.apply(registry, e, *components.find("Shape"), {{"shape", "circle"}, {"space", "screen"}}).ok());
    CHECK(registry.get<Shape>(e).shape == ShapeKind::Circle);
}

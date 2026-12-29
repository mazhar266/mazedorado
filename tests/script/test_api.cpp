// Every function of docs/lua-api.md, with right and wrong arguments.
#include "world.hpp"

#include <cstring>

#include "maze/core/log.hpp"
#include "maze/core/path.hpp"
#include "maze/platform/files.hpp"

using namespace maze;
using maze::test::World;

namespace {

std::string wav() {
    std::string data(44 + 8820, '\0');
    const auto put = [&](std::size_t at, std::uint32_t v, int bytes) {
        for (int i = 0; i < bytes; ++i)
            data[at + static_cast<std::size_t>(i)] = static_cast<char>(v >> (8 * i));
    };
    std::memcpy(data.data(), "RIFF", 4);
    put(4, static_cast<std::uint32_t>(data.size() - 8), 4);
    std::memcpy(data.data() + 8, "WAVEfmt ", 8);
    put(16, 16, 4);
    put(20, 1, 2);
    put(22, 1, 2);
    put(24, 44100, 4);
    put(28, 88200, 4);
    put(32, 2, 2);
    put(34, 16, 2);
    std::memcpy(data.data() + 36, "data", 4);
    put(40, 8820, 4);
    return data;
}

}  // namespace

TEST_CASE("maze.spawn") {
    World w;
    w.script("scripts/b", "return { properties = { damage = 1, speed = 2 } }");
    w.prefab("prefabs/b", R"({"version": 1, "name": "bullet", "tags": ["p"], "components": {
        "Transform": {"position": [1, 2, 5]}, "Sprite": {"layer": 3, "flip_x": true}, "RigidBody": {},
        "Script": {"script": "scripts/b", "properties": {"speed": 3}}}})");
    w.prefab("prefabs/plain", R"({"version": 1, "components": {}})");
    w.lua(R"(
        local e = maze.spawn("prefabs/b")
        local x, y = e:position()
        assert(x == 1 and y == 2 and e:name() == "bullet" and e:has_tag("p"))
        e = maze.spawn("prefabs/b", { x = 10, y = 20, rotation = 90, velocity_x = 5, velocity_y = -6, name = "n",
            tags = { "q", "r" }, properties = { damage = 9 }, components = { Sprite = { layer = 8 } } })
        x, y = e:position()
        assert(x == 10 and y == 20 and e:rotation() == 90 and e:get("Transform", "position")[3] == 5)
        x, y = e:velocity()
        assert(x == 5 and y == -6 and e:name() == "n" and e:has_tag("q") and e:has_tag("r") and not e:has_tag("p"))
        assert(e:get("Sprite", "layer") == 8 and e:get("Sprite", "flip_x") == true)
        local p = e:script().properties
        assert(p.damage == 9 and p.speed == 3)
        e = maze.spawn("prefabs/b", { x = 4 })
        x, y = e:position()
        assert(x == 4 and y == 2)
        x, y = maze.spawn("prefabs/plain", { x = 1, y = 1 }):position()
        assert(x == 1 and y == 1)
        assert(maze.spawn("prefabs/plain", {}):valid())
    )");
    const std::size_t before = w.registry.size();
    w.fails("maze.spawn()", "chunks/c2:1: maze.spawn: argument 1 (prefab) must be a string, got nothing");
    w.fails("maze.spawn('prefabs/none')", "maze.spawn: there is no asset \"prefabs/none\"");
    w.fails("maze.spawn('scripts/b')", "has the type script, expected prefab");
    w.fails("maze.spawn('prefabs/b', 5)", "maze.spawn: argument 2 (options) must be a table, got a number");
    w.fails("maze.spawn('prefabs/b', { z = 1 })", "unknown key \"z\" in options");
    w.fails("maze.spawn('prefabs/b', { 1 })", "unknown key");
    w.fails("maze.spawn('prefabs/b', { x = 'a' })", "options.x must be a number, got a string");
    w.fails("maze.spawn('prefabs/b', { x = 0/0 })", "options.x must be a finite number");
    w.fails("maze.spawn('prefabs/b', { name = 1 })", "options.name must be a string");
    w.fails("maze.spawn('prefabs/b', { tags = 'x' })", "options.tags must be a list of strings");
    w.fails("maze.spawn('prefabs/b', { tags = { x = 'y' } })", "options.tags must be a list of strings");
    w.fails("maze.spawn('prefabs/b', { properties = 1 })", "options.properties must be a table");
    w.fails("maze.spawn('prefabs/b', { properties = { f = print } })", "options.properties.f is a function");
    w.fails("maze.spawn('prefabs/b', { components = { Foo = {} } })", "there is no component \"Foo\"");
    w.fails("maze.spawn('prefabs/b', { components = { Sprite = { foo = 1 } } })", "foo");
    w.fails("maze.spawn('prefabs/b', { components = { Sprite = 1 } })", "options.components.Sprite must be a table");
    w.fails("maze.spawn('prefabs/plain', { velocity_x = 1 })", "has no RigidBody");
    w.fails("maze.spawn('prefabs/plain', { properties = { a = 1 } })", "has no script");
    w.step();
    CHECK_EQ(w.registry.size(), before);
}

TEST_CASE("maze.create, find, find_all, quit and state") {
    World w;
    w.script("scripts/s", "return { hello = 1 }");
    w.lua(R"(
        local e = maze.create({ name = "bar", tags = { "ui" }, components = {
            Transform = { position = { 3, 4 }, rotation = 45 }, Shape = { size = { 32, 4 }, color = { 255, 0, 0 } },
            Collider = { collides_with = {} }, Script = { script = "scripts/s", properties = {} } } })
        assert(maze.find("bar") == e and e:get("Shape").size[2] == 4 and e:rotation() == 45)
        assert(e:script().hello == 1 and #e:get("Collider", "collides_with") == 0)
        assert(maze.find("nobody") == nil and #maze.find_all("nobody") == 0)
        local second = maze.create({ name = "bar", tags = { "ui" } })
        assert(maze.find("bar") == e)
        local all = maze.find_all("ui")
        assert(#all == 2 and all[1] == e and all[2] == second)
        e:destroy()
        assert(maze.find("bar") == second and #maze.find_all("ui") == 1)
        assert(maze.create({}):name() == "")
        assert(type(maze.state) == "table")
        maze.quit()
    )");
    CHECK(w.state.quit);
    const std::size_t before = w.registry.size();
    w.fails("maze.create()", "maze.create: argument 1 (definition) must be a table, got nothing");
    w.fails("maze.create({ foo = 1 })", "unknown key \"foo\"");
    w.fails("maze.create({ components = { Shape = { size = 'x' } } })", "size");
    w.fails("maze.create({ components = { Shape = { layer = 1.5 } } })", "layer");
    w.fails("maze.create({ prefab = 'prefabs/none' })", "prefabs/none");
    w.fails("maze.find()", "maze.find: argument 1 (name) must be a string");
    w.fails("maze.find_all({})", "maze.find_all: argument 1 (tag) must be a string, got a table");
    CHECK_EQ(w.registry.size(), before);
}

TEST_CASE("entity names, tags and transform") {
    World w;
    w.actor("e", "return {}");
    w.step();
    w.lua(R"(
        local e = maze.find("e")
        e:set_name("new"); assert(e:name() == "new" and maze.find("new") == e)
        assert(not e:has_tag("a")); e:remove_tag("a"); e:add_tag("a"); e:add_tag("a")
        assert(e:has_tag("a")); e:remove_tag("a"); assert(not e:has_tag("a"))
        e:set_position(1, 2.5); local x, y = e:position(); assert(x == 1 and y == 2.5)
        e:set_rotation(30); assert(e:rotation() == 30)
        e:set_scale(2, 3); x, y = e:scale(); assert(x == 2 and y == 3)
        e:teleport(100, 200); x, y = e:position(); assert(x == 100 and y == 200)
        assert(e:get("Transform", "position")[1] == e:get("Transform").position[1])
    )");
    const Entity e = find_by_name(w.registry, "new");
    CHECK_EQ(interpolated_transform(w.registry, e, 0.0f).position.x, 100.0f);   // no slide
    w.lua(R"(maze.find("new"):set_position(0, 0))");
    CHECK_EQ(interpolated_transform(w.registry, e, 0.5f).position.x, 50.0f);
    w.lua("maze.create({ name = 'bare' })");
    for (const auto& [call, message] : std::initializer_list<std::pair<const char*, const char*>>{
             {"set_name(1)", "entity:set_name: argument 1 (name) must be a string, got a number"},
             {"has_tag()", "entity:has_tag: argument 1 (tag) must be a string"},
             {"add_tag(1)", "entity:add_tag: argument 1 (tag)"},
             {"remove_tag({})", "entity:remove_tag: argument 1 (tag)"},
             {"set_position(1)", "entity:set_position: argument 2 (y) must be a number, got nothing"},
             {"set_position('1', 2)", "argument 1 (x) must be a number, got a string"},
             {"set_position(1/0, 2)", "argument x must be a finite number"},
             {"set_position(1e300, 2)", "argument x is too large"},
             {"teleport(1)", "entity:teleport: argument 2 (y)"},
             {"set_rotation()", "entity:set_rotation: argument 1 (degrees)"},
             {"set_scale(1)", "entity:set_scale: argument 2 (y)"},
             {"velocity()", "entity:velocity: entity \"new\" has no RigidBody"},
             {"set_velocity(1, 2)", "has no RigidBody"},
             {"apply_impulse(1, 2)", "has no RigidBody"},
             {"apply_force(1, 2)", "has no RigidBody"},
             {"mass()", "has no RigidBody"},
             {"play('x')", "has no SpriteAnimation"},
             {"foo()", "attempt to call a nil value (method 'foo')"},
         }) {
        w.fails(std::string("maze.find('new'):") + call, message);
    }
    w.fails("maze.find('bare'):position()", "entity:position: entity \"bare\" has no Transform");
    w.fails("maze.find('new').position()", "entity:position: must be called on an entity with a colon");
}

TEST_CASE("physics functions of entities") {
    World w;
    const Entity e = w.registry.create();
    w.registry.add<Name>(e, {"body"});
    w.registry.add<Transform>(e);
    w.add<Collider>(e, [&](auto& c) {
        c.size = {32.0f, 32.0f};
        c.density = 2.0f;
    });
    w.registry.add<RigidBody>(e);
    w.step();
    w.lua(R"(
        local e = maze.find("body")
        assert(math.abs(e:mass() - 2) < 0.01, e:mass())
        e:set_velocity(3, 4); local x, y = e:velocity(); assert(x == 3 and y == 4)
        e:set_velocity(0, 0); e:apply_impulse(20, 0)
    )");
    w.step();
    w.lua(R"(
        local e = maze.find("body")
        assert(math.abs(e:velocity() - 10) < 0.1, e:velocity())
        e:set_velocity(0, 0); e:apply_force(120, 0)
    )");
    w.step();
    w.lua(R"(assert(math.abs(maze.find("body"):velocity() - 1) < 0.05))");
    w.step();
    w.lua(R"(assert(math.abs(maze.find("body"):velocity() - 1) < 0.05))");
    w.fails("maze.find('body'):set_velocity(1)", "entity:set_velocity: argument 2 (y)");
    w.fails("maze.find('body'):apply_impulse(0/0, 1)", "finite");
}

TEST_CASE("components") {
    World w;
    w.actor("e", "return {}");
    w.lua(R"(
        local e = maze.find("e")
        assert(e:has("Transform") and not e:has("Sprite") and e:get("Sprite") == nil and e:get("Sprite", "layer") == nil)
        e:add("Sprite", { layer = 4 / 2, color = { 255.0, 0, 0 }, flip_x = true })
        assert(e:get("Sprite", "layer") == 2 and e:get("Sprite").flip_x == true)
        local c = e:get("Sprite", "color"); assert(c[1] == 255 and c[2] == 0 and c[4] == 255)
        c[1] = 0; assert(e:get("Sprite", "color")[1] == 255)
        e:add("Sprite", { layer = 7 }); assert(e:get("Sprite").flip_x == true and e:get("Sprite", "layer") == 7)
        e:set("Sprite", { layer = 9 }); assert(e:get("Sprite", "layer") == 9)
        e:add("Shape"); assert(e:has("Shape") and e:get("Shape", "shape") == "rect")
        e:remove("Shape"); e:remove("Shape"); assert(not e:has("Shape"))
    )");
    w.fails("maze.find('e'):has('Foo')", "entity:has: there is no component \"Foo\"");
    w.fails("maze.find('e'):get()", "entity:get: argument 1 (component) must be a string");
    w.fails("maze.find('e'):get('Sprite', 'foo')", "entity:get: Sprite has no field \"foo\"");
    w.fails("maze.find('e'):set('Shape', {})", "entity \"e\" has no Shape, use add");
    w.fails("maze.find('e'):set('Sprite')", "entity:set: argument 2 (fields) must be a table");
    w.fails("maze.find('e'):set('Sprite', { layer = 'x' })", "layer");
    w.fails("maze.find('e'):set('Sprite', { layer = 1, foo = 1 })", "foo");
    w.lua("assert(maze.find('e'):get('Sprite', 'layer') == 9)");   // nothing was changed
    w.fails("maze.find('e'):set('Sprite', { layer = print })", "fields.layer is a function");
    w.fails("maze.find('e'):add('Shape', 5)", "entity:add: argument 2 (fields) must be a table");
    w.fails("maze.find('e'):remove('Foo')", "entity:remove: there is no component \"Foo\"");
    w.fails("maze.find('e'):call(5)", "entity:call: argument 1 (name) must be a string");
}

TEST_CASE("maze.input") {
    World w;
    InputMap map;
    map.actions = {{"fire", {"key:space"}}};
    map.axes = {{"move", {"key:a"}, {"key:d"}, {}}};
    REQUIRE(w.input.set_map(map).ok());
    w.lua("assert(not maze.input.down('fire') and maze.input.axis('move') == 0 and maze.input.wheel() == 0)");
    CHECK(w.input.simulate("key:space", 1.0f).ok());
    CHECK(w.input.simulate("key:a", 1.0f).ok());
    w.input.simulate_mouse({330.0f, 180.0f});
    w.state.view.center = {1000.0f, 0.0f};
    w.state.view.zoom = 2.0f;
    w.step();
    w.lua(R"(
        assert(maze.input.down("fire") and maze.input.pressed("fire") and not maze.input.released("fire"))
        assert(maze.input.axis("move") == -1)
        local x, y = maze.input.mouse_screen(); assert(x == 330 and y == 180)
        x, y = maze.input.mouse(); assert(math.abs(x - 1005) < 0.01 and math.abs(y) < 0.01)
        assert(maze.input.gamepad_connected() == false)
    )");
    CHECK(w.input.simulate("key:space", 0.0f).ok());
    w.step();
    w.lua("assert(maze.input.released('fire') and not maze.input.down('fire') and not maze.input.pressed('fire'))");
    for (const char* f : {"down", "pressed", "released"}) {
        w.fails(std::string("maze.input.") + f + "()",
                std::string("maze.input.") + f + ": argument 1 (action) must be a string");
    }
    w.fails("maze.input.axis(1)", "maze.input.axis: argument 1 (axis) must be a string, got a number");
}

TEST_CASE("maze.physics") {
    World w;
    for (int i = 0; i < 3; ++i) {
        const Entity e = w.registry.create();
        w.registry.add<Name>(e, {std::string(1, static_cast<char>('a' + i))});
        w.add<Transform>(e, [&](auto& c) { c.position = {100.0f * static_cast<float>(i + 1), 0.0f, 0.0f}; });
        w.add<Collider>(e, [&](auto& c) {
            c.size = {20.0f, 20.0f};
            c.sensor = i == 1;
            c.layer = i == 2 ? "wall" : "default";
        });
    }
    w.step();
    w.lua(R"(
        local a, b, c = maze.find("a"), maze.find("b"), maze.find("c")
        local hit = maze.physics.raycast(0, 0, 500, 0)
        assert(hit.entity == a and math.abs(hit.x - 90) < 0.1 and math.abs(hit.y) < 0.1)
        assert(math.abs(hit.normal_x + 1) < 0.01 and math.abs(hit.normal_y) < 0.01 and math.abs(hit.distance - 90) < 0.1)
        assert(maze.physics.raycast(0, 0, 500, 0, { ignore = a }).entity == c)
        assert(maze.physics.raycast(0, 0, 500, 0, { ignore = a, sensors = true }).entity == b)
        assert(maze.physics.raycast(0, 0, 500, 0, { layers = { "wall" } }).entity == c)
        assert(maze.physics.raycast(0, 50, 500, 50) == nil and maze.physics.raycast(0, 0, 0, 0) == nil)
        local list = maze.physics.overlap_box(200, 0, 300, 10)
        assert(#list == 2 and list[1] == a and list[2] == c)
        assert(#maze.physics.overlap_box(200, 0, 300, 10, { sensors = true }) == 3)
        list = maze.physics.overlap_circle(100, 0, 5, {})
        assert(#list == 1 and list[1] == a and #maze.physics.overlap_circle(0, 0, 5) == 0)
        maze.physics.set_gravity(0, 500)
        local x, y = maze.physics.gravity(); assert(x == 0 and y == 500)
        a:destroy()
        hit = maze.physics.raycast(0, 0, 500, 0)
        assert(hit.entity == c and math.abs(hit.distance - 290) < 0.1)
        assert(#maze.physics.overlap_circle(100, 0, 5) == 0)
    )");
    w.fails("maze.physics.raycast(1, 2, 3)", "maze.physics.raycast: argument 4 (y2) must be a number, got nothing");
    w.fails("maze.physics.raycast(1, 2, 3, 4, 5)", "argument 5 (filter) must be a table");
    w.fails("maze.physics.overlap_box(1, 2, 3)", "maze.physics.overlap_box: argument 4 (height)");
    w.fails("maze.physics.overlap_box(1, 2, -3, 1)", "must not be negative");
    w.fails("maze.physics.overlap_circle(1, 2)", "maze.physics.overlap_circle: argument 3 (radius)");
    w.fails("maze.physics.overlap_circle(1, 2, 3, { layer = 'x' })", "unknown key \"layer\" in filter");
    w.fails("maze.physics.overlap_circle(1, 2, 3, { ignore = 5 })", "filter.ignore must be an entity");
    w.fails("maze.physics.overlap_circle(1, 2, 3, { sensors = 1 })", "filter.sensors must be true or false");
    w.fails("maze.physics.set_gravity(1)", "maze.physics.set_gravity: argument 2 (y)");
}

TEST_CASE("an entity in on_destroy is not found by queries") {
    World w;
    const Entity e = w.actor("a", R"(
        local T = {}
        function T:on_destroy()
            maze.state.hit = maze.physics.raycast(0, 0, 500, 0)
            maze.state.near = #maze.physics.overlap_circle(100, 0, 50)
        end
        return T)");
    w.registry.get<Transform>(e).position.x = 100.0f;
    w.registry.add<Collider>(e);
    const Entity behind = w.actor("b", "return {}");
    w.registry.get<Transform>(behind).position.x = 300.0f;
    w.registry.add<Collider>(behind);
    w.step();
    w.lua(R"(maze.find("a"):destroy(); assert(maze.state.hit.entity == maze.find("b") and maze.state.near == 0)
             assert(math.abs(maze.state.hit.distance - 284) < 0.1))");
}

TEST_CASE("maze.audio.set_pitch") {
    World w;
    w.asset("sounds/a", "sound", "a.wav", wav());
    w.lua(R"(
        local v = maze.audio.play("sounds/a", { loop = true })
        maze.audio.set_pitch(v, 1.3)
        maze.audio.set_pitch(v, 0.001)
        assert(maze.audio.playing(v))
        maze.audio.stop(v)
        maze.audio.set_pitch(v, 1)
    )");
    w.fails("maze.audio.set_pitch(1)", "maze.audio.set_pitch: argument 2 (pitch)");
    w.fails("maze.audio.set_pitch(1, 0)", "pitch must be more than 0");
    w.fails("maze.audio.set_pitch('x', 1)", "maze.audio.set_pitch: argument 1 (voice)");
}

TEST_CASE("maze.audio") {
    World w;
    w.asset("sounds/a", "sound", "a.wav", wav());
    w.lua(R"(
        local v = maze.audio.play("sounds/a", { volume = 0.5, pitch = 1.5, loop = true })
        assert(math.type(v) == "integer")
        maze.audio.set_volume(v, 0.2)
        assert(type(maze.audio.playing(v)) == "boolean")
        maze.audio.stop(v)
        assert(maze.audio.playing(v) == false and maze.audio.playing(12345) == false)
        maze.audio.stop(v)
        maze.audio.play("sounds/a")
        maze.audio.play_music("sounds/a", { volume = 0.5, fade = 0.1, loop = false })
        maze.audio.set_master_volume(0.5); maze.audio.set_sfx_volume(0.25); maze.audio.set_music_volume(0)
    )");
    CHECK_EQ(w.audio->music(), AssetId("sounds/a"));
    CHECK_EQ(w.audio->master_volume(), 0.5f);
    CHECK_EQ(w.audio->bus_volume(AudioBus::Sfx), 0.25f);
    CHECK_EQ(w.audio->bus_volume(AudioBus::Music), 0.0f);
    w.lua("maze.audio.stop_music(0.1); maze.audio.stop_music()");
    CHECK(w.audio->music().empty());
    w.fails("maze.audio.play()", "maze.audio.play: argument 1 (sound) must be a string");
    w.fails("maze.audio.play('sounds/none')", "there is no asset \"sounds/none\"");
    w.fails("maze.audio.play('sounds/a', { fade = 1 })", "unknown key \"fade\"");
    w.fails("maze.audio.play('sounds/a', { pitch = 0 })", "pitch must be more than 0");
    w.fails("maze.audio.play('sounds/a', { loop = 1 })", "options.loop must be true or false");
    w.fails("maze.audio.stop()", "maze.audio.stop: argument 1 (voice) must be a voice");
    w.fails("maze.audio.set_volume(1)", "maze.audio.set_volume: argument 2 (volume)");
    w.fails("maze.audio.set_volume(1, -1)", "must not be negative");
    w.fails("maze.audio.playing('x')", "maze.audio.playing: argument 1 (voice)");
    w.fails("maze.audio.play_music('sounds/a', { pitch = 1 })", "unknown key \"pitch\"");
    w.fails("maze.audio.play_music(1)", "maze.audio.play_music: argument 1 (sound)");
    w.fails("maze.audio.stop_music('x')", "maze.audio.stop_music: argument 1 (fade)");
    for (const char* f : {"set_master_volume", "set_sfx_volume", "set_music_volume"}) {
        w.fails(std::string("maze.audio.") + f + "()", std::string(f) + ": argument 1 (volume)");
    }
}

TEST_CASE("maze.scene") {
    World w;
    w.lua("assert(maze.scene.current() == '' and not maze.scene.loading() and not maze.scene.paused())");
    w.fails("maze.scene.load()", "maze.scene.load: argument 1 (scene) must be a string");
    w.fails("maze.scene.load('scenes/none')", "there is no asset \"scenes/none\"");
    w.fails("maze.scene.set_paused()", "maze.scene.set_paused: argument 1 (paused) must be true or false, got nothing");
}

TEST_CASE("maze.camera") {
    World w;
    w.state.view.center = {100.0f, 50.0f};
    w.state.view.zoom = 2.0f;
    w.lua(R"(
        local x, y = maze.camera.to_world(320, 180); assert(x == 100 and y == 50)
        x, y = maze.camera.to_screen(110, 50); assert(math.abs(x - 340) < 0.001 and math.abs(y - 180) < 0.001)
        local bx, by, bw, bh = maze.camera.bounds()
        assert(math.abs(bx + 60) < 0.01 and math.abs(by + 40) < 0.01 and math.abs(bw - 320) < 0.01 and math.abs(bh - 180) < 0.01)
        local sw, sh = maze.camera.screen_size(); assert(sw == 640 and sh == 360)
    )");
    w.fails("maze.camera.to_world(1)", "maze.camera.to_world: argument 2 (y)");
    w.fails("maze.camera.to_screen()", "maze.camera.to_screen: argument 1 (x)");
}

TEST_CASE("maze.tilemap") {
    World w;
    w.asset("textures/tiles", "texture", "tiles.png", "");
    const Image white{32, 16, std::vector<std::uint8_t>(32 * 16 * 4, 255)};
    REQUIRE(write_png(white, path_to_utf8(w.dir / "tiles.png")).ok());
    w.asset("maps/m", "tilemap", "m.tmj", R"({
        "type": "map", "version": "1.10", "orientation": "orthogonal", "infinite": false, "width": 3, "height": 2,
        "tilewidth": 16, "tileheight": 16,
        "tilesets": [{"firstgid": 1, "name": "t", "image": "tiles.png", "imagewidth": 32, "imageheight": 16,
            "tilewidth": 16, "tileheight": 16, "tilecount": 2, "columns": 2, "margin": 0, "spacing": 0,
            "tiles": [{"id": 1, "properties": [{"name": "solid", "type": "bool", "value": true}]}]}],
        "layers": [
            {"type": "tilelayer", "name": "ground", "id": 2, "width": 3, "height": 2, "x": 0, "y": 0,
             "opacity": 1, "visible": true, "data": [1, 2, 0, 0, 0, 1]},
            {"type": "objectgroup", "name": "coins", "id": 1, "objects": [
                {"id": 4, "name": "c", "type": "gold", "x": 8, "y": 8, "width": 4, "height": 2, "rotation": 0,
                 "properties": [{"name": "value", "type": "int", "value": 5}]},
                {"id": 5, "name": "", "type": "", "x": 20, "y": 10, "width": 0, "height": 0, "point": true, "rotation": 0}]}
        ]})");
    const Entity e = w.registry.create();
    w.registry.add<Name>(e, {"map"});
    w.add<Transform>(e, [&](auto& c) { c.position = {100.0f, 200.0f, 0.0f}; });
    w.add<Tilemap>(e, [&](auto& c) { c.map = AssetId("maps/m"); });
    w.lua(R"(
        local map = maze.find("map")
        local width, height = maze.tilemap.size(map); assert(width == 48 and height == 32)
        local list = maze.tilemap.objects(map, "coins")
        assert(#list == 2)
        local c = list[1]
        assert(c.id == 4 and c.name == "c" and c.type == "gold" and c.x == 110 and c.y == 209)
        assert(c.width == 4 and c.height == 2 and c.rotation == 0 and c.properties.value == 5)
        assert(list[2].x == 120 and list[2].y == 210 and next(list[2].properties) == nil)
        assert(#maze.tilemap.objects(map, "none") == 0)
        assert(maze.tilemap.tile(map, "ground", 101, 201) == 1 and maze.tilemap.tile(map, "ground", 133, 215) == 0)
        assert(maze.tilemap.tile(map, "ground", 140, 220) == 1 and maze.tilemap.tile(map, "ground", 99, 201) == 0)
        assert(maze.tilemap.solid(map, 117, 201) and not maze.tilemap.solid(map, 101, 201))
        assert(not maze.tilemap.solid(map, 1000, 201) and not maze.tilemap.solid(map, 117, 199))
        map:set_scale(2, 2)
        assert(maze.tilemap.solid(map, 133, 201) and maze.tilemap.size(map) == 96)
        map:set_scale(1, 1)
        assert(maze.tilemap.tile(map, "none", 0, 0) == 0 and maze.tilemap.solid(map, 105, 205) == false)
    )");
    w.fails("maze.tilemap.size()", "maze.tilemap.size: argument 1 (entity) must be an entity, got nothing");
    w.fails("maze.tilemap.objects(maze.find('map'))", "maze.tilemap.objects: argument 2 (layer)");
    w.fails("maze.tilemap.tile(maze.find('map'), 'x', 1)", "maze.tilemap.tile: argument 4 (y)");
    w.fails("maze.tilemap.solid(maze.find('map'), 1)", "maze.tilemap.solid: argument 3 (y)");
    w.fails("maze.tilemap.size(maze.create({ name = 'x' }))", "entity \"x\" has no Tilemap");
}

TEST_CASE("maze.timer") {
    World w;
    w.lua(R"(
        local s = maze.state
        s.after, s.every, s.stopped, s.cancelled = 0, 0, 0, 0
        maze.timer.after(1, function() s.after = s.after + 1 end)
        maze.timer.every(0.5, function() s.every = s.every + 1 end)
        maze.timer.every(0, function() s.stopped = s.stopped + 1; return s.stopped < 3 end)
        local t = maze.timer.after(0, function() s.cancelled = 1 end)
        maze.timer.cancel(t); maze.timer.cancel(t)
        local self_cancel; self_cancel = maze.timer.every(0, function() s.n = (s.n or 0) + 1; maze.timer.cancel(self_cancel) end)
    )");
    w.step(59);
    w.lua("assert(maze.state.after == 0 and maze.state.every == 1 and maze.state.stopped == 3)");
    w.step(1);
    w.lua(
        "assert(maze.state.after == 1 and maze.state.every == 2 and maze.state.cancelled == 0 and maze.state.n == 1)");
    w.step(600);
    w.lua("assert(maze.state.after == 1 and maze.state.every == 22, maze.state.every)");
    // Owner, and timers made inside a timer.
    w.lua(R"(
        local e = maze.create({ name = "owner" })
        maze.timer.every(0, function() maze.state.owned = (maze.state.owned or 0) + 1 end, e)
        maze.timer.after(0, function() maze.timer.after(0, function() maze.state.nested = true end) end)
    )");
    w.step();
    w.lua("assert(maze.state.owned == 1 and not maze.state.nested); maze.find('owner'):destroy()");
    w.step(2);
    w.lua("assert(maze.state.owned == 1 and maze.state.nested)");
    w.fails("maze.timer.after()", "maze.timer.after: argument 1 (seconds) must be a number");
    w.fails("maze.timer.after(-1, print)", "must not be negative");
    w.fails("maze.timer.every(0/0, print)", "maze.timer.every: argument seconds must be a finite number");
    w.fails("maze.timer.every(1)", "maze.timer.every: argument 2 (fn) must be a function, got nothing");
    w.fails("maze.timer.after(1, print, 5)", "argument 3 (owner) must be an entity, got a number");
    w.fails("maze.timer.cancel()", "maze.timer.cancel: argument 1 (timer) must be a timer");
}

TEST_CASE("maze.events") {
    World w;
    w.lua(R"(
        local got = {}
        local h1 = maze.events.on("hit", function(a, b, c) got[#got + 1] = a + (c or 0); assert(b == nil) end)
        local h2; h2 = maze.events.on("hit", function(a) got[#got + 1] = a * 10; maze.events.off(h2) end)
        maze.events.emit("hit", 1, nil, 2)
        maze.events.emit("hit", 5)
        maze.events.emit("nobody", 5)
        assert(table.concat(got, " ") == "3 10 5")
        maze.events.off(h1); maze.events.off(h1)
        maze.events.emit("hit", 1)
        assert(#got == 3)
        -- A handler added by a handler gets the next event.
        local n = 0
        maze.events.on("add", function() maze.events.on("add", function() n = n + 1 end) end)
        maze.events.emit("add"); assert(n == 0)
        maze.events.emit("add"); assert(n == 1)
        local e = maze.create({})
        local owned = 0
        maze.events.on("o", function() owned = owned + 1 end, e)
        maze.events.emit("o"); e:destroy(); maze.events.emit("o")
        assert(owned == 1)
    )");
    w.fails("maze.events.on()", "maze.events.on: argument 1 (name) must be a string");
    w.fails("maze.events.on('x')", "maze.events.on: argument 2 (fn) must be a function");
    w.fails("maze.events.on('x', print, {})", "argument 3 (owner) must be an entity");
    w.fails("maze.events.off('x')", "maze.events.off: argument 1 (handler) must be a handler");
    w.fails("maze.events.emit()", "maze.events.emit: argument 1 (name) must be a string");
}

TEST_CASE("maze.save round trip") {
    World w;
    w.lua(R"(
        local data = { level = 3, time = 1.5, whole = 2.0, big = math.maxinteger, small = math.mininteger, done = true, off = false,
            name = "Zoë \"x\"\n\0end", list = { 1, "two", { three = 3 } }, empty = {}, ["1"] = "string key",
            nested = { a = { b = { c = -0.25 } } }, tiny = 1e-300 }
        assert(not maze.save.exists("slot_1") and maze.save.read("slot_1") == nil)
        assert(select("#", maze.save.read("slot_1")) == 1)
        assert(maze.save.write("slot_1", data) == true and maze.save.exists("slot_1"))
        local function same(a, b)
            if type(a) ~= "table" or type(b) ~= "table" then return math.type(a) == math.type(b) and a == b end
            for k, v in pairs(a) do if not same(v, b[k]) then return false end end
            for k in pairs(b) do if a[k] == nil then return false end end
            return true
        end
        assert(same(data, maze.save.read("slot_1")))
        assert(maze.save.write("list", { 1, 2, 3 }) and #maze.save.read("list") == 3)
        assert(maze.save.write("empty", {}) and next(maze.save.read("empty")) == nil)
        assert(table.concat(maze.save.list(), " ") == "empty list slot_1")
        assert(maze.save.delete("list") == true and maze.save.delete("list") == true)
        assert(not maze.save.exists("list") and #maze.save.list() == 2)
        local shared = { 1 }
        assert(maze.save.write("shared", { a = shared, b = shared }))
    )");
    w.fails("maze.save.write('x')", "maze.save.write: argument 2 (data) must be a table");
    w.fails("maze.save.write('x', 5)", "maze.save.write: argument 2 (data) must be a table");
    w.fails("maze.save.write('x', { a = { b = print } })", "data.a.b is a function");
    w.fails("maze.save.write('x', { e = maze.create({}) })", "data.e is an entity");
    w.fails("maze.save.write('x', { 1, 2, [4] = 4 })", "data is not a list with the keys 1 to n");
    w.fails("maze.save.write('x', { 1, a = 2 })", "data mixes string keys and numbers");
    w.fails("maze.save.write('x', { [1.5] = 2 })", "data has a key that is a number");
    w.fails("maze.save.write('x', { [true] = 2 })", "data has a key that is a boolean");
    w.fails("maze.save.write('x', { [0] = 2 })", "data is not a list");
    w.fails("local t = {} t.t = { t } maze.save.write('x', t)", "contains itself");
    w.fails("local t = {} for i = 1, 200 do t = { t } end maze.save.write('x', t)", "nested too deeply");
    w.fails("maze.save.write('x', { 0/0 })", "data[1] is not a finite number");
    w.fails("maze.save.write('x', { a = '\\xff' })", "data.a is not valid UTF-8");
    w.fails("maze.save.write('x', { ['\\xff'] = 1 })", "not valid UTF-8");
    w.lua("assert(not maze.save.exists('x'))");
}

TEST_CASE("maze.save with hostile names and files") {
    World w;
    for (const char* name :
         {"", "../x", "..", ".", "a/b", "a\\\\b", "C:x", "a.json", "a b", "a\\0b", "\\xc3\\xa4", "~", "*"}) {
        for (const char* f : {"write", "read", "exists", "delete"}) {
            w.fails(std::string("maze.save.") + f + "('" + name + "', {})", std::string("maze.save.") + f + ": \"");
        }
    }
    w.fails("maze.save.exists(('x'):rep(65))", "is not a valid slot name");
    w.lua("assert(maze.save.exists(('x'):rep(64)) == false)");
    w.fails("maze.save.read()", "maze.save.read: argument 1 (slot) must be a string");
    w.fails("maze.save.delete({})", "maze.save.delete: argument 1 (slot) must be a string");
    CHECK_FALSE(std::filesystem::exists(w.dir / "x.json"));
    w.write("saves/broken.json", "{ \"a\": ");
    w.write("saves/number.json", "5");
    w.write("saves/deep.json", std::string(50000, '[') + std::string(50000, ']'));
    w.lua(R"(
        for _, slot in ipairs({ "broken", "number", "deep" }) do
            local data, message = maze.save.read(slot)
            assert(data == nil and type(message) == "string", slot)
        end
    )");
    // A folder in the place of the file: writing fails with a message.
    std::filesystem::create_directories(w.dir / "saves" / "folder.json" / "x");
    w.lua("local ok, message = maze.save.write('folder', {}) assert(ok == nil and type(message) == 'string')");
}

TEST_CASE("maze.time, maze.math and maze.debug") {
    World w;
    w.state.fps = 59.5;
    w.step(3);
    w.lua(R"(
        assert(math.abs(maze.time.now() - 3 / 60) < 1e-9 and maze.time.step() == 1 / 60 and maze.time.fps() == 59.5)
        local m = maze.math
        local function near(a, b) return math.abs(a - b) < 1e-9 end
        assert(m.clamp(5, 1, 3) == 3 and m.clamp(-5, 1, 3) == 1 and math.type(m.clamp(2, 1, 3)) == "integer")
        assert(m.lerp(10, 20, 0.25) == 12.5 and m.length(3, 4) == 5 and m.distance(1, 1, 4, 5) == 5)
        local x, y = m.normalize(0, 5); assert(x == 0 and y == 1)
        x, y = m.normalize(0, 0); assert(x == 0 and y == 0)
        assert(m.angle(1, 0) == 0 and m.angle(0, 1) == 90 and m.angle(-1, 0) == 180 and m.angle(0, -1) == -90)
        for _, d in ipairs({ -270, -90, 0, 30, 45, 90, 180, 270, 725 }) do
            x, y = m.direction(d)
            assert(near(x, math.cos(math.rad(d))) and near(y, math.sin(math.rad(d))), d)
        end
        x, y = m.direction(90); assert(x == 0 and y == 1)
        assert(maze.debug.colliders_shown() == false)
        maze.debug.show_colliders(true)
        assert(maze.debug.colliders_shown() == true)
    )");
    CHECK(w.state.show_colliders);
    w.fails("maze.math.clamp(1, 2)", "maze.math.clamp: argument 3 (max)");
    w.fails("maze.math.clamp(1, 3, 2)", "min must not be more than max");
    w.fails("maze.math.lerp(1, 2)", "maze.math.lerp: argument 3 (t)");
    w.fails("maze.math.length(1)", "maze.math.length: argument 2 (y)");
    w.fails("maze.math.distance(1, 2, 3)", "maze.math.distance: argument 4 (y2)");
    w.fails("maze.math.normalize('x', 1)", "maze.math.normalize: argument 1 (x)");
    w.fails("maze.math.angle(1)", "maze.math.angle: argument 2 (y)");
    w.fails("maze.math.direction()", "maze.math.direction: argument 1 (degrees)");
    w.fails("maze.debug.show_colliders()", "maze.debug.show_colliders: argument 1 (show)");
}

TEST_CASE("maze.log and print") {
    World w;
    const std::uint64_t before = log::recent().empty() ? 0 : log::recent().back().sequence;
    w.lua(R"(
        local e = maze.create({ name = "e" })
        maze.log.debug("d", 1); maze.log.info("i", nil, 1.5, true); maze.log.warn(e); maze.log.error(); print("p", {} ~= nil)
        maze.log.info("{} %s")
    )");
    std::vector<std::pair<log::Level, std::string>> lines;
    for (const auto& m : log::recent(before))
        lines.emplace_back(m.level, m.text);
    using L = log::Level;
    const std::vector<std::pair<log::Level, std::string>> expected = {
        {L::Debug, "d 1"}, {L::Info, "i nil 1.5 true"}, {L::Warn, "entity \"e\""},
        {L::Error, ""},    {L::Info, "p true"},         {L::Info, "{} %s"}};
    CHECK(lines == expected);
    w.fails("maze.log.info(setmetatable({}, { __tostring = function() error('no text') end }))", "no text");
}

TEST_CASE("maze.window") {
    World w;
    w.lua("assert(maze.window.fullscreen() == false) assert(maze.window.focused() == true)");
    w.lua("maze.window.set_fullscreen(true) assert(maze.window.fullscreen() == true)");
    CHECK(w.state.fullscreen);  // the runtime does the rest
    w.fails("maze.window.set_fullscreen('yes')", "on");
    w.fails("maze.window.set_fullscreen()", "on");

    w.scripts->clear_errors();
    w.actor("menu", R"(
        local Menu = {}
        function Menu:on_start()
            maze.state.lost, maze.state.gained = 0, 0
            maze.events.on("window:focus_lost", function()
                assert(not maze.window.focused())
                maze.state.lost = maze.state.lost + 1
                maze.scene.set_paused(true)
            end, self.entity)
            maze.events.on("window:focus_gained", function()
                maze.state.gained = maze.state.gained + 1
            end, self.entity)
        end
        return Menu
    )");
    w.step(2);
    w.lua("assert(maze.state.lost == 0 and maze.state.gained == 0)");
    w.state.focused = false;
    w.step(3);
    w.lua("assert(maze.state.lost == 1 and maze.state.gained == 0)");
    w.state.focused = true;  // the game is still paused
    w.step(3);
    w.lua("assert(maze.state.lost == 1 and maze.state.gained == 1)");
    CHECK(w.scripts->errors().empty());
}

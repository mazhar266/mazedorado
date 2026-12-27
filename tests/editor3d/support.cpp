#include "support.hpp"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_process.h>

#include <cstdio>
#include <cstdlib>
#include <string_view>

#include "maze/gpu/device.hpp"

namespace maze::editor {

bool has_card() {
    static const bool found = [] {
        const Result<std::unique_ptr<gpu::Device>> device = gpu::Device::create();
        // One line that CI looks for.
        if (device) {
            const gpu::Capabilities& card = device.value()->capabilities();
            std::printf("\ngpu tests: device %s (%s)\n", card.adapter.c_str(), gpu::to_string(card.backend));
        } else {
            std::printf("\ngpu tests: skipped, %s\n", device.error().c_str());
        }
        std::fflush(stdout);
        return device.ok();
    }();
    const char* wish = std::getenv("MAZE_GPU_TESTS");
    if (!found && wish && std::string_view(wish) == "require")
        FAIL("these tests need a graphics card or a software driver");
    return found;
}

TempDir::TempDir(const std::string& name) : path_(std::filesystem::absolute(path_from_utf8("tmp-" + name))) {
    std::filesystem::remove_all(path_);
    std::filesystem::create_directories(path_);
}
TempDir::~TempDir() {
    std::error_code error;
    std::filesystem::remove_all(path_, error);
}
std::filesystem::path TempDir::write(const std::string& file, const std::string& text) const {
    REQUIRE_OK(write_text(path_ / path_from_utf8(file), text));
    return path_ / path_from_utf8(file);
}

Json read_json(const std::filesystem::path& file) {
    const Result<std::string> text = read_text(file);
    REQUIRE_OK(text);
    return Json::parse(text.value());
}

void write_robot(const std::filesystem::path& file) {
    GlbWriter w;
    const auto box = [&](Vec3 center, Vec3 size, int material) {
        std::vector<float> positions, normals;
        std::vector<std::uint16_t> indices;
        for (int axis = 0; axis < 3; ++axis)
            for (const float side : {-1.0f, 1.0f}) {
                const auto first = static_cast<std::uint16_t>(positions.size() / 3);
                for (const Vec2 corner : {Vec2{-1, -1}, Vec2{1, -1}, Vec2{1, 1}, Vec2{-1, 1}}) {
                    float p[3], n[3] = {0, 0, 0};
                    p[axis] = side;
                    p[(axis + 1) % 3] = corner.x;
                    p[(axis + 2) % 3] = corner.y;
                    n[axis] = side;
                    positions.insert(positions.end(), {center.x + p[0] * size.x / 2, center.y + p[1] * size.y / 2,
                                                       center.z + p[2] * size.z / 2});
                    normals.insert(normals.end(), {n[0], n[1], n[2]});
                }
                for (const int i : side > 0 ? std::vector<int>{0, 1, 2, 0, 2, 3} : std::vector<int>{0, 2, 1, 0, 3, 2})
                    indices.push_back(static_cast<std::uint16_t>(first + i));
            }
        const int p = w.accessor("VEC3", positions), n = w.accessor("VEC3", normals), i = w.accessor("SCALAR", indices);
        return w.mesh({{"POSITION", p}, {"NORMAL", n}}, i, {{"material", material}});
    };
    const auto material = [&](const char* name, Json color) {
        w.add("materials", {{"name", name},
                            {"pbrMetallicRoughness", {{"baseColorFactor", std::move(color)}, {"metallicFactor", 0}}}});
    };
    material("shirt", {0.1, 0.3, 0.8, 1});
    material("skin", {0.9, 0.6, 0.35, 1});
    const int body = box({0, 0.6f, 0}, {0.8f, 1.2f, 0.5f}, 0);
    const int head = box({0, 1.45f, 0}, {0.5f, 0.5f, 0.5f}, 1);
    const int arm = box({0, -0.4f, 0}, {0.2f, 0.9f, 0.2f}, 1);
    w.json["nodes"][static_cast<std::size_t>(body)]["name"] = "body";
    w.json["nodes"][static_cast<std::size_t>(body)]["children"] = {head, arm};
    w.json["nodes"][static_cast<std::size_t>(arm)]["name"] = "arm";
    w.json["nodes"][static_cast<std::size_t>(arm)]["translation"] = {0.55, 1.1, 0};
    const int times = w.accessor("SCALAR", std::vector<float>{0, 0.5f, 1});
    const int turns = w.accessor("VEC4", std::vector<float>{0, 0, 0, 1, -0.643f, 0, 0, 0.766f, 0, 0, 0, 1});
    w.add("animations",
          {{"name", "wave"},
           {"channels", Json::array({{{"sampler", 0}, {"target", {{"node", arm}, {"path", "rotation"}}}}})},
           {"samplers", Json::array({{{"input", times}, {"output", turns}}})}});
    w.json["scenes"] = Json::array({{{"nodes", {body}}}});
    w.json["scene"] = 0;
    const std::vector<std::byte> data = w.glb();
    REQUIRE_OK(write_bytes(file, data));
}

std::filesystem::path new_game(const TempDir& dir) {
    const std::filesystem::path game = dir.path() / "game";
    REQUIRE_OK(create_project({game, "Three", 640, 360, Dimension::Three}));
    // Most tests want an empty scene, not the playground of a new project.
    REQUIRE_OK(write_text(game / "scenes/main.json", start_scene_3d().dump(2)));
    return game;
}

std::unique_ptr<EditorSession> open_session(const std::filesystem::path& game) {
    EditorSession::Config config;
    config.project_dir = game;
    config.hidden_window = true;
    config.one_step_per_frame = true;
    Result<std::unique_ptr<EditorSession>> session = EditorSession::open(config);
    REQUIRE_OK(session);
    return std::move(session).value();
}

const EntityTemplate& kind(const std::string& label) {
    for (const EntityTemplate& entity : entity_templates(Dimension::Three))
        if (entity.label == label) return entity;
    FAIL("no template " << label);
    return entity_templates().front();
}

int run_app(const std::filesystem::path& project, const TempDir& dir, const std::string& steps, int draw_every) {
    AppOptions options;
    options.project = project;
    options.script = dir.write("steps.json", steps);
    options.hidden = true;
    options.draw_every = static_cast<std::uint64_t>(draw_every);
    const Errors errors;
    const int code = App(options).run();
    CHECK(errors.text() == "");
    return code;
}

int run_player(std::vector<std::string> arguments) {
    arguments.insert(arguments.begin(), MAZE_PLAYER_PROGRAM);
    std::vector<const char*> list;
    for (const std::string& argument : arguments)
        list.push_back(argument.c_str());
    list.push_back(nullptr);
    SDL_Process* process = SDL_CreateProcess(list.data(), false);
    REQUIRE_MESSAGE(process, SDL_GetError());
    int code = -1;
    SDL_WaitProcess(process, true, &code);
    SDL_DestroyProcess(process);
    return code;
}

Errors::Errors() : start(0) {
    if (const std::vector<log::Message> all = log::recent(); !all.empty()) start = all.back().sequence;
}
std::string Errors::text() const {
    std::string found;
    for (const log::Message& message : log::recent(start))
        if (message.level == log::Level::Error) found += message.text + "\n";
    return found;
}

}  // namespace maze::editor

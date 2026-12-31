// The documentation is true: the games of the tutorials work after every step, and links lead somewhere.
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_process.h>
#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_stdinc.h>
#include <doctest/doctest.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "maze/core/path.hpp"
#include "maze/platform/files.hpp"
#include "tutorial.hpp"
#ifdef MAZE_ENABLE_3D
#include "maze/gpu/device.hpp"
#endif

namespace fs = std::filesystem;
using namespace maze;
using namespace maze::docs;

namespace {

const std::string root = MAZE_SOURCE_DIR;

struct Run {
    int code = -1;
    std::string log;
    bool good() const { return code == 0 && log.find("[error]") == std::string::npos; }
};

Run run_player(std::vector<std::string> arguments) {
    arguments.insert(arguments.begin(), MAZE_PLAYER_PROGRAM);
    for (const char* option : {"--fixed", "--hidden", "--strict", "--no-hot-reload"})
        arguments.emplace_back(option);
    std::vector<const char*> list;
    for (const std::string& argument : arguments)
        list.push_back(argument.c_str());
    list.push_back(nullptr);
    const SDL_PropertiesID properties = SDL_CreateProperties();
    SDL_SetPointerProperty(properties, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, static_cast<void*>(list.data()));
    SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
    SDL_SetBooleanProperty(properties, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
    SDL_Process* process = SDL_CreateProcessWithProperties(properties);
    SDL_DestroyProperties(properties);
    REQUIRE_MESSAGE(process, SDL_GetError());
    Run run;
    std::size_t size = 0;
    if (void* output = SDL_ReadProcess(process, &size, &run.code)) {
        run.log.assign(static_cast<const char*>(output), size);
        SDL_free(output);
    }
    SDL_DestroyProcess(process);
    return run;
}

Tutorial tutorial(const std::string& file, const std::string& game) {
    const Result<std::string> text = read_text(path_from_utf8(root + "/docs/" + file));
    REQUIRE_MESSAGE(text.ok(), (text.ok() ? "" : text.error()));
    const fs::path output = fs::absolute("tutorial-" + game);
    fs::remove_all(output);
    fs::create_directories(output);
    return {text.value(), game, root + "/samples", path_to_utf8(output)};
}

// Builds and runs the steps, and gives what went wrong in the first bad one.
std::string play(const Tutorial& tutorial, const std::vector<std::string>& options, int& steps) {
    std::string problem;
    steps = 0;
    const Result<void> built = build_tutorial(tutorial, [&](const std::string& step) {
        ++steps;
        if (!problem.empty()) return;
        std::vector<std::string> arguments = {tutorial.output + "/" + tutorial.game, "--frames", "120"};
        arguments.insert(arguments.end(), options.begin(), options.end());
        const Run run = run_player(arguments);
        std::printf("%s: %s\n", step.c_str(), run.good() ? "good" : "bad");
        if (!run.good()) problem = step + ": maze_player ended with " + std::to_string(run.code) + "\n" + run.log;
    });
    return built.ok() ? problem : built.error();
}

void replace(std::string& text, std::string_view from, std::string_view to) {
    const std::size_t at = text.find(from);
    REQUIRE(at != std::string::npos);
    text.replace(at, from.size(), to);
}

#ifdef MAZE_ENABLE_3D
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

// Software drivers draw slowly: small pictures, and only some of them.
const std::vector<std::string> small_pictures = {"--window", "160x90", "--draw-every", "40"};
#endif

}  // namespace

TEST_CASE("links in the documentation lead somewhere") {
    std::vector<std::string> files = {root + "/README.md", root + "/samples/README.md"};
    for (const fs::directory_entry& entry : fs::recursive_directory_iterator(path_from_utf8(root + "/docs")))
        if (entry.path().extension() == ".md") files.push_back(path_to_utf8(entry.path()));
    for (const std::string& file : files) {
        CAPTURE(file);
        CHECK(dead_links(file) == "");
    }
}

TEST_CASE("the 2D tutorial works after every step") {
    int steps = 0;
    CHECK(play(tutorial("tutorial.md", "star-catcher"), {}, steps) == "");
    CHECK(steps == 5);
}

TEST_CASE("a mistake in the tutorial is found") {
    Tutorial broken = tutorial("tutorial.md", "star-catcher");
    int steps = 0;
    SUBCASE("a missing comma in a scene") {
        replace(broken.text, "\"Transform\": { \"position\": [16, 16] },", "\"Transform\": { \"position\": [16, 16] }");
        CHECK(play(broken, {}, steps).starts_with("Step 3: stars: maze_player ended with 1"));
    }
    SUBCASE("a misspelled function in a script") {
        replace(broken.text, "self.entity:set_rotation(self.entity:rotation()",
                "self.entity:rotate(self.entity:rotation()");
        CHECK(play(broken, {}, steps).starts_with("Step 3: stars: maze_player ended with 3"));
    }
    SUBCASE("a line that is not in the file any more") {
        replace(broken.text, "| self.entity:set_velocity( -->", "| self.entity:move( -->");
        CHECK(play(broken, {}, steps).find("the file has no line with: self.entity:move(") != std::string::npos);
    }
    SUBCASE("a sample file that is gone") {
        replace(broken.text, "`samples/platformer/sounds/coin.wav`", "`samples/platformer/sounds/money.wav`");
        CHECK(play(broken, {}, steps).find("cannot copy samples/platformer/sounds/money.wav") != std::string::npos);
    }
    SUBCASE("a block without a file") {
        replace(broken.text, "`star-catcher/project.json` describes", "This describes");
        CHECK(play(broken, {}, steps).find("does not say in which file") != std::string::npos);
    }
}

#ifdef MAZE_ENABLE_3D
TEST_CASE("3D: the tutorial works after every step") {
    if (!has_card()) return;
    int steps = 0;
    const Tutorial game = tutorial("tutorial-3d.md", "firefly-island");
    CHECK(play(game, small_pictures, steps) == "");
    CHECK(steps == 8);

    // The finished game can be won. The recording catches all fireflies; one of them needs a crate.
    const Run run = run_player({game.output + "/" + game.game, "--draw-every", "0", "--frames", "1800", "--input",
                                root + "/tests/docs/firefly-island.json"});
    CAPTURE(run.log);
    CHECK(run.good());
    CHECK(run.log.find("all fireflies caught") != std::string::npos);
}

TEST_CASE("3D: a mistake in the tutorial is found") {
    if (!has_card()) return;
    Tutorial broken = tutorial("tutorial-3d.md", "firefly-island");
    replace(broken.text, "\"Collider3D\": {} } },", "\"Colider3D\": {} } },");
    int steps = 0;
    CHECK(play(broken, small_pictures, steps)
              .starts_with("Step 2: somebody who walks and jumps: maze_player ended with 1"));
}
#endif

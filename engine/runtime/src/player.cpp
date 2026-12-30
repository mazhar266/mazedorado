#include "maze/runtime/player.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <format>
#include <optional>
#include <string_view>

#include "benchmark.hpp"
#include "maze/core/log.hpp"
#include "maze/core/path.hpp"
#include "maze/platform/files.hpp"
#include "maze/platform/input.hpp"
#include "maze/runtime/engine.hpp"
#include "maze/runtime/version.hpp"
#include "maze/script/script_system.hpp"

namespace maze {
namespace {

enum ExitCode { kOk = 0, kNotStarted = 1, kUsage = 2, kScriptError = 3, kGraphicsLost = 4 };

constexpr std::string_view kHelp =
    "maze_player <project folder> [options]\n"
    "Without a folder: the project beside maze_player, or in the folder \"game\" beside it.\n"
    "  --scene <id>          start with another scene\n"
    "  --frames <n>          stop after n frames\n"
    "  --fixed               one step per frame, without waiting for real time\n"
    "  --hidden              do not show the window\n"
    "  --input <file>        replay input from a JSON file\n"
    "  --screenshot <file>   write the last frame as PNG (needs --frames)\n"
    "  --draw-every <n>      draw only every n-th frame, 0: none; the game runs the same\n"
    "  --draw-last <n>       draw only the last n frames (needs --frames), for a\n"
    "                        screenshot as good as in a run that draws them all\n"
    "  --window <w>x<h>      size of the window, instead of the project's\n"
    "  --fullscreen          fill the screen, instead of the project's setting\n"
    "  --windowed            do not fill the screen\n"
    "  --graphics <key>=<v>  a graphics setting that wins over the project and its\n"
    "                        scripts; can be repeated; only for 3D projects\n"
    "  --benchmark <file>    measure 1000 frames, or --frames, as fast as possible and\n"
    "                        write the times as JSON; switches --fixed on\n"
    "  --strict              stop with exit code 3 at the first script error\n"
    "  --log <level>         trace, debug, info, warn, error\n"
    "  --no-hot-reload\n"
    "  --version\n";

struct Options {
    EngineConfig engine;
    std::uint64_t frames = 0;  // 0: no limit
    std::uint64_t draw_last = 0;  // 0: not asked for
    std::string input_file;
    std::string screenshot;
    std::string benchmark;
    bool strict = false;
    bool help = false;
    bool version = false;
    log::Level log_level = log::Level::Info;
};

constexpr std::uint64_t kBenchmarkFrames = 1000;
constexpr double kLoadingPictureAfter = 0.5;  // seconds; for shorter times it would only flicker

Result<Vec2> parse_size(std::string_view text) {
    int width = 0, height = 0;
    const char* end = text.data() + text.size();
    const auto w = std::from_chars(text.data(), end, width);
    if (w.ec == std::errc() && w.ptr != end && *w.ptr == 'x') {
        const auto h = std::from_chars(w.ptr + 1, end, height);
        if (h.ec == std::errc() && h.ptr == end && width > 0 && height > 0 && width <= 16384 && height <= 16384)
            return Vec2{static_cast<float>(width), static_cast<float>(height)};
    }
    return Error{"--window needs a size such as 1920x1080"};
}

// "bloom=false", "quality=low"
Result<void> parse_graphics(std::string_view text, Json& out) {
    const std::size_t equals = text.find('=');
    if (equals == 0 || equals == std::string_view::npos || equals + 1 == text.size())
        return Error{"--graphics needs a setting such as quality=low or bloom=false"};
    const std::string value(text.substr(equals + 1));
    Result<Json> parsed = parse_json(value, "--graphics");
    out[std::string(text.substr(0, equals))] = parsed ? parsed.value() : Json(value);
    return {};
}

Result<Options> parse(const std::vector<std::string>& arguments) {
    Options o;
    for (std::size_t i = 0; i < arguments.size(); ++i) {
        const std::string& name = arguments[i];
        std::string value;
        for (std::string_view with_value : {"--scene", "--frames", "--input", "--screenshot", "--log", "--window",
                                            "--benchmark", "--draw-every", "--draw-last", "--graphics"}) {
            if (name != with_value) continue;
            if (i + 1 >= arguments.size() || arguments[i + 1].empty()) return Error{name + " needs a value"};
            value = arguments[++i];
        }
        if (name == "--scene") {
            if (!AssetId::is_valid_text(value)) return Error{std::format("\"{}\" is not a valid scene ID", value)};
            o.engine.start_scene = AssetId(value);
        } else if (name == "--frames") {
            const char* end = value.data() + value.size();
            const auto parsed = std::from_chars(value.data(), end, o.frames);
            if (parsed.ec != std::errc() || parsed.ptr != end || o.frames == 0)
                return Error{"--frames needs a whole number above 0"};
        } else if (name == "--draw-every") {
            const char* end = value.data() + value.size();
            const auto parsed = std::from_chars(value.data(), end, o.engine.draw_every);
            if (parsed.ec != std::errc() || parsed.ptr != end) return Error{"--draw-every needs a whole number"};
        } else if (name == "--draw-last") {
            const char* end = value.data() + value.size();
            const auto parsed = std::from_chars(value.data(), end, o.draw_last);
            if (parsed.ec != std::errc() || parsed.ptr != end || o.draw_last == 0)
                return Error{"--draw-last needs a whole number above 0"};
        } else if (name == "--fixed") {
            o.engine.one_step_per_frame = true;
        } else if (name == "--hidden") {
            o.engine.hidden_window = true;
        } else if (name == "--input") {
            o.input_file = value;
        } else if (name == "--screenshot") {
            o.screenshot = value;
        } else if (name == "--window") {
            const Result<Vec2> size = parse_size(value);
            if (!size) return Error{size.error()};
            o.engine.window_size = size.value();
        } else if (name == "--fullscreen" || name == "--windowed") {
            o.engine.fullscreen = name == "--fullscreen";
        } else if (name == "--graphics") {
            if (const Result<void> valid = parse_graphics(value, o.engine.graphics); !valid)
                return Error{valid.error()};
        } else if (name == "--benchmark") {
            o.benchmark = value;
            o.engine.one_step_per_frame = true;
        } else if (name == "--strict") {
            o.strict = true;
        } else if (name == "--no-hot-reload") {
            o.engine.hot_reload = false;
        } else if (name == "--log") {
            if (value == "trace")
                o.log_level = log::Level::Trace;
            else if (value == "debug")
                o.log_level = log::Level::Debug;
            else if (value == "info")
                o.log_level = log::Level::Info;
            else if (value == "warn")
                o.log_level = log::Level::Warn;
            else if (value == "error")
                o.log_level = log::Level::Error;
            else
                return Error{std::format("unknown log level \"{}\"", value)};
        } else if (name == "--help" || name == "-h") {
            o.help = true;
        } else if (name == "--version") {
            o.version = true;
        } else if (name.starts_with("-")) {
            return Error{std::format("unknown option {}", name)};
        } else if (name.empty() || !o.engine.project_dir.empty()) {
            return Error{std::format("unexpected argument \"{}\"", name)};
        } else {
            o.engine.project_dir = path_from_utf8(name);
        }
    }
    if (o.help || o.version) return o;
    if (o.draw_last != 0) {
        if (o.frames == 0) return Error{"--draw-last needs --frames"};
        if (o.engine.draw_every != 1) return Error{"--draw-last and --draw-every do not go together"};
        o.engine.draw_every = 0;
        o.engine.draw_from = o.frames - std::min(o.frames, o.draw_last);
    }
    if (!o.benchmark.empty() && o.engine.draw_every != 1)
        return Error{"--draw-every and --benchmark do not go together: a benchmark measures drawing"};
    if (!o.benchmark.empty() && o.frames == 0) o.frames = kBenchmarkFrames;
    if (!o.screenshot.empty() && o.frames == 0) return Error{"--screenshot needs --frames"};
    return o;
}

struct ReplayEntry {
    std::uint64_t frame = 0;  // applied before this frame; the first frame is 0
    std::string binding;      // empty: a mouse position
    float value = 0.0f;
    Vec2 mouse;
};

Result<std::vector<ReplayEntry>> load_replay(const std::string& file) {
    Result<std::string> text = read_text(path_from_utf8(file));
    if (!text) return Error{text.error()};
    Result<Json> parsed = parse_json(text.value(), file);
    if (!parsed) return Error{parsed.error()};
    if (!parsed.value().is_array()) return Error{file + ": expected a list"};

    std::vector<ReplayEntry> result;
    Input check;  // knows the binding names
    for (std::size_t i = 0; i < parsed.value().size(); ++i) {
        const Json& j = parsed.value()[i];
        const auto fail = [&](const std::string& what) {
            return Error{std::format("{}: entry {}: {}", file, i, what)};
        };
        if (!j.is_object()) return fail("expected an object");
        for (const auto& [key, value] : j.items())
            if (key != "frame" && key != "binding" && key != "value" && key != "mouse")
                return fail(std::format("unknown key \"{}\"", key));
        ReplayEntry entry;
        if (!j.contains("frame") || !j["frame"].is_number_unsigned()) return fail("\"frame\" must be a whole number");
        entry.frame = j["frame"];
        if (j.contains("binding") == j.contains("mouse")) return fail("needs either \"binding\" or \"mouse\"");
        if (j.contains("mouse")) {
            if (j.contains("value")) return fail("\"value\" belongs to \"binding\"");
            try {
                from_json(j["mouse"], entry.mouse);
            } catch (const std::exception&) { return fail("\"mouse\" must be [x, y]"); }
        } else {
            if (!j["binding"].is_string()) return fail("\"binding\" must be a string");
            if (!j.contains("value") || !j["value"].is_number()) return fail("\"value\" must be a number");
            entry.binding = j["binding"];
            entry.value = j["value"];
            if (Result<void> known = check.simulate(entry.binding, entry.value); !known) return fail(known.error());
        }
        result.push_back(std::move(entry));
    }
    std::stable_sort(result.begin(), result.end(), [](const auto& a, const auto& b) { return a.frame < b.frame; });
    return result;
}

bool is_device_event(const SDL_Event& event) {
    return (event.type >= SDL_EVENT_KEY_DOWN && event.type < SDL_EVENT_FINGER_DOWN) ||
           event.type == SDL_EVENT_WINDOW_FOCUS_LOST;
}

// A box is for a person who started a game with a double click and sees no terminal. A test must never wait for one.
bool boxes_allowed(const Options& options) {
    if (options.engine.hidden_window || options.strict || options.frames != 0) return false;
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) return false;
    const char* name = SDL_GetCurrentVideoDriver();
    const std::string_view driver = name ? name : "";
    const bool real = !driver.empty() && driver != "dummy" && driver != "offscreen";
    if (!real) SDL_QuitSubSystem(SDL_INIT_VIDEO);
    return real;  // video stays on for the box
}

void show_error(const Options& options, const std::filesystem::path& log_file, std::string text) {
    if (!boxes_allowed(options)) return;
    if (!log_file.empty()) text += "\n\nMore is in the log file:\n" + path_to_utf8(log_file);
    if (!SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Mazedorado", text.c_str(), nullptr))
        log::debug("cannot show a message box: {}", SDL_GetError());
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

bool has_project(const std::filesystem::path& dir) {
    std::error_code error;
    return std::filesystem::is_regular_file(dir / "project.json", error);
}

// Nobody said which game to run. Explains it, and offers the sample game of the package. Empty: nothing to run.
std::filesystem::path ask_for_game(const Options& options) {
    if (!boxes_allowed(options)) return {};
    std::filesystem::path sample = executable_dir() / "samples" / "warm-by-nightfall";
    std::string sample_name;
    if (has_project(sample)) {
        if (const Result<Project> project = Project::load(sample)) sample_name = "Play " + project.value().name;
    }
    std::string text = "There is no game beside this program.\n\n"
                       "To start a game, write in a terminal:\n"
                       "    maze_player <folder of the game>\n"
                       "On Windows you can also drag the folder onto maze_player.\n\n"
                       "Or put the game in a folder with the name \"game\" beside maze_player.\n"
                       "Then a double click on maze_player starts it.\n\n"
                       "The folder of a game has a file project.json.";
    const SDL_MessageBoxButtonData buttons[] = {
        {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Close"},
        {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, sample_name.c_str()},
    };
    SDL_MessageBoxData box = {};
    box.flags = SDL_MESSAGEBOX_INFORMATION;
    box.title = "Mazedorado";
    box.message = text.c_str();
    box.numbuttons = sample_name.empty() ? 1 : 2;
    box.buttons = buttons;
    int button = 0;
    if (!SDL_ShowMessageBox(&box, &button)) button = 0;
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
    return button == 1 ? sample : std::filesystem::path();
}

// Returns the log file, or nothing if there is none.
std::filesystem::path configure_log(const Options& options) {
    log::Config config;
    config.level = options.log_level;
    // A broken project is reported by Engine::create; until then there is no folder for the log.
    if (Result<Project> project = Project::load(options.engine.project_dir)) {
        if (auto dir = preference_dir(project.value().organization, project.value().id); dir)
            config.file = dir.value() / "log.txt";
    }
    Result<void> done = log::configure(config);
    if (!done) log::warn("{}", done.error());
    log::info("{}", engine_version_text());
    return done ? config.file : std::filesystem::path();
}

}  // namespace

std::filesystem::path game_beside(const std::filesystem::path& program_dir) {
    for (const std::filesystem::path& dir : {program_dir, program_dir / "game"})
        if (has_project(dir)) return dir;
    return {};
}

int run_player(const std::vector<std::string>& arguments) {
    Result<Options> parsed = parse(arguments);
    if (!parsed) {
        std::fprintf(stderr, "maze_player: %s\n\n%s", parsed.error().c_str(), kHelp.data());
        return kUsage;
    }
    Options& options = parsed.value();
    if (options.help) {
        std::fputs(kHelp.data(), stdout);
        return kOk;
    }
    if (options.version) {
        std::puts(engine_version_text().c_str());
        return kOk;
    }
    if (options.engine.project_dir.empty()) options.engine.project_dir = game_beside(executable_dir());
    if (options.engine.project_dir.empty()) {
        std::fprintf(stderr, "maze_player: the project folder is missing\n\n%s", kHelp.data());
        options.engine.project_dir = ask_for_game(options);
        if (options.engine.project_dir.empty()) return kUsage;
    }
    std::vector<ReplayEntry> replay;
    if (!options.input_file.empty()) {
        Result<std::vector<ReplayEntry>> loaded = load_replay(options.input_file);
        if (!loaded) {
            std::fprintf(stderr, "maze_player: %s\n", loaded.error().c_str());
            return kUsage;
        }
        replay = std::move(loaded).value();
    }
    // Only for somebody who sits before the window. Tests, recordings and benchmarks start without it.
    if (options.input_file.empty() && options.frames == 0 && !options.strict && !options.engine.hidden_window &&
        !options.engine.one_step_per_frame)
        options.engine.loading_picture = kLoadingPictureAfter;
    const std::filesystem::path log_file = configure_log(options);

    Result<std::unique_ptr<Engine>> created = Engine::create(options.engine);
    if (!created) {
        log::error("cannot start the project: {}", created.error());
        show_error(options, log_file, "The game cannot start.\n\n" + created.error());
        return kNotStarted;
    }
    Engine& engine = *created.value();
    // Real devices must not disturb a replay.
    if (!options.input_file.empty()) engine.set_event_hook(is_device_event);

    std::optional<Benchmark> benchmark;
    if (!options.benchmark.empty()) benchmark.emplace(engine, options.frames);

    std::size_t next_entry = 0;
    bool screenshot_taken = false;
    while (true) {
        const std::uint64_t frame = engine.frame_count();
        for (; next_entry < replay.size() && replay[next_entry].frame <= frame; ++next_entry) {
            const ReplayEntry& entry = replay[next_entry];
            if (entry.binding.empty())
                engine.input().simulate_mouse(entry.mouse);
            else if (Result<void> r = engine.input().simulate(entry.binding, entry.value); !r)
                log::error("{}", r.error());
        }
        const bool last = options.frames != 0 && frame + 1 >= options.frames;
        if (last && !options.screenshot.empty()) {
            engine.request_screenshot(path_from_utf8(options.screenshot));
            screenshot_taken = true;
        }
        const bool go_on = engine.frame();
        if (!graphics_working(engine.renderer())) {
            log::error("the game cannot go on without the graphics card");
            benchmark.reset();
            created.value().reset();  // the box must not lie behind the window
            show_error(options, log_file,
                       "The graphics card stopped working, for example because its driver was replaced or crashed. "
                       "Please start the game again.");
            return kGraphicsLost;
        }
        if (benchmark) benchmark->frame_done();
        if (options.strict && engine.scripts().error_count() > 0) {
            log::error("stopped after a script error because of --strict");
            return kScriptError;
        }
        if (last || !go_on) break;
    }
    if (!options.screenshot.empty() && !screenshot_taken)
        log::error("no screenshot: the game ended before frame {}", options.frames);
    if (benchmark) {
        if (Result<void> r = benchmark->write(path_from_utf8(options.benchmark)); !r) {
            log::error("cannot write the benchmark: {}", r.error());
            return kNotStarted;
        }
    }
    return kOk;
}

}  // namespace maze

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
#include "maze/script/script_system.hpp"

namespace maze {
namespace {

enum ExitCode { kOk = 0, kNotStarted = 1, kUsage = 2, kScriptError = 3, kGraphicsLost = 4 };

constexpr std::string_view kHelp =
    "maze_player <project folder> [options]\n"
    "  --scene <id>          start with another scene\n"
    "  --frames <n>          stop after n frames\n"
    "  --fixed               one step per frame, without waiting for real time\n"
    "  --hidden              do not show the window\n"
    "  --input <file>        replay input from a JSON file\n"
    "  --screenshot <file>   write the last frame as PNG (needs --frames)\n"
    "  --draw-every <n>      draw only every n-th frame, 0: none; the game runs the same\n"
    "  --window <w>x<h>      size of the window, instead of the project's\n"
    "  --benchmark <file>    measure 1000 frames, or --frames, as fast as possible and\n"
    "                        write the times as JSON; switches --fixed on\n"
    "  --strict              stop with exit code 3 at the first script error\n"
    "  --log <level>         trace, debug, info, warn, error\n"
    "  --no-hot-reload\n";

struct Options {
    EngineConfig engine;
    std::uint64_t frames = 0;  // 0: no limit
    std::string input_file;
    std::string screenshot;
    std::string benchmark;
    bool strict = false;
    bool help = false;
    log::Level log_level = log::Level::Info;
};

constexpr std::uint64_t kBenchmarkFrames = 1000;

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

Result<Options> parse(const std::vector<std::string>& arguments) {
    Options o;
    for (std::size_t i = 0; i < arguments.size(); ++i) {
        const std::string& name = arguments[i];
        std::string value;
        for (std::string_view with_value :
             {"--scene", "--frames", "--input", "--screenshot", "--log", "--window", "--benchmark", "--draw-every"}) {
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
        } else if (name.starts_with("-")) {
            return Error{std::format("unknown option {}", name)};
        } else if (name.empty() || !o.engine.project_dir.empty()) {
            return Error{std::format("unexpected argument \"{}\"", name)};
        } else {
            o.engine.project_dir = path_from_utf8(name);
        }
    }
    if (o.help) return o;
    if (o.engine.project_dir.empty()) return Error{"the project folder is missing"};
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

void configure_log(const Options& options) {
    log::Config config;
    config.level = options.log_level;
    // A broken project is reported by Engine::create; until then there is no folder for the log.
    if (Result<Project> project = Project::load(options.engine.project_dir)) {
        if (auto dir = preference_dir(project.value().organization, project.value().id); dir)
            config.file = dir.value() / "log.txt";
    }
    if (Result<void> r = log::configure(config); !r) log::warn("{}", r.error());
}

}  // namespace

int run_player(const std::vector<std::string>& arguments) {
    Result<Options> parsed = parse(arguments);
    if (!parsed) {
        std::fprintf(stderr, "maze_player: %s\n\n%s", parsed.error().c_str(), kHelp.data());
        return kUsage;
    }
    const Options& options = parsed.value();
    if (options.help) {
        std::fputs(kHelp.data(), stdout);
        return kOk;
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
    configure_log(options);

    Result<std::unique_ptr<Engine>> created = Engine::create(options.engine);
    if (!created) {
        log::error("cannot start the project: {}", created.error());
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

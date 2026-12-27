#include "ui/app.hpp"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_messagebox.h>
#include <SDL3/SDL_video.h>
#include <imgui.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <charconv>
#include <cstdio>

#include "maze/assets/asset_manager.hpp"
#include "maze/core/log.hpp"
#include "maze/platform/files.hpp"
#include "maze/platform/input.hpp"
#include "maze/platform/window.hpp"
#include "maze/runtime/version.hpp"
#include "maze/script/script_system.hpp"
#include "model/session.hpp"
#include "ui/editor_ui.hpp"
#include "ui/fonts/font_files.hpp"
#include "ui/imgui_layer.hpp"
#include "ui/scripted_input.hpp"

namespace maze::editor {

namespace {
constexpr std::size_t kMaxRecent = 6;
}

std::string usage() {
    return "Usage: maze_editor [project folder] [options]\n"
           "  --scene <id>          open this scene instead of the start scene\n"
           "  --size <w>x<h>        window size\n"
           "  --font <file>         use this font too, for letters that the panels cannot show\n"
           "  --settings <folder>   keep the settings of the editor in this folder\n"
           "  --version             print the version and stop\n"
           "\n"
           "For tests and screenshots:\n"
           "  --frames <n>          stop after n frames\n"
           "  --screenshot <file>   write the last frame as PNG (needs --frames or --script)\n"
           "  --script <file>       run the steps in this file, then stop\n"
           "  --draw-every <n>      draw only every n-th frame and the screenshots, to be faster\n"
           "  --hidden              do not show the window\n";
}

Result<AppOptions> parse_options(const std::vector<std::string>& arguments) {
    AppOptions options;
    const auto number = [](std::string_view text, auto& value) {
        const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
        return error == std::errc() && end == text.data() + text.size() && value > 0;
    };
    for (std::size_t i = 0; i < arguments.size(); ++i) {
        const std::string& argument = arguments[i];
        if (argument == "--hidden") {
            options.hidden = true;
            continue;
        }
        if (!argument.starts_with("--")) {
            if (!options.project.empty()) return Error{"only one project folder can be given"};
            options.project = path_from_utf8(argument);
            continue;
        }
        const auto known = {"--scene",  "--size", "--frames",     "--screenshot",
                            "--script", "--font", "--draw-every", "--settings"};
        if (std::find(known.begin(), known.end(), argument) == known.end()) return Error{"unknown option " + argument};
        if (i + 1 >= arguments.size()) return Error{argument + " needs a value"};
        const std::string& value = arguments[++i];
        if (argument == "--scene") {
            if (!AssetId::is_valid_text(value)) return Error{"\"" + value + "\" is not a scene ID"};
            options.scene = AssetId(value);
        } else if (argument == "--frames") {
            std::uint64_t frames = 0;
            if (!number(value, frames)) return Error{"--frames needs a number above 0"};
            options.frames = frames;
        } else if (argument == "--draw-every") {
            if (!number(value, options.draw_every)) return Error{"--draw-every needs a number above 0"};
        } else if (argument == "--size") {
            const std::size_t x = value.find('x');
            if (x == std::string::npos || !number(std::string_view(value).substr(0, x), options.width) ||
                !number(std::string_view(value).substr(x + 1), options.height))
                return Error{"--size needs a value such as 1280x720"};
        } else if (argument == "--screenshot") {
            options.screenshot = path_from_utf8(value);
        } else if (argument == "--settings") {
            options.settings = path_from_utf8(value);
        } else if (argument == "--font") {
            options.fonts.push_back(path_from_utf8(value));
        } else {
            options.script = path_from_utf8(value);
        }
    }
    if (!options.screenshot.empty() && !options.frames && options.script.empty())
        return Error{"--screenshot needs --frames or --script"};
    return options;
}

App::App(AppOptions options) : options_(std::move(options)) {}

App::~App() {
    close_project();
    close_start_screen();
}

std::filesystem::path App::settings_dir() const {
    if (!options_.settings.empty()) return options_.settings;
    if (scripted()) return {};  // tests neither read nor change the user's settings
    Result<std::filesystem::path> dir = preference_dir("mazedorado", "editor");
    return dir ? dir.value() : std::filesystem::path{};
}

std::vector<std::filesystem::path> App::fonts() const {
    std::vector<std::filesystem::path> files = options_.fonts;
    if (const std::filesystem::path settings = settings_dir(); !settings.empty())
        for (std::filesystem::path& file : fonts_in(settings / "fonts"))
            files.push_back(std::move(file));
    return files;
}

int App::run() {
    if (!options_.script.empty()) {
        Result<ScriptedInput> script = ScriptedInput::load(options_.script);
        if (!script) {
            std::fprintf(stderr, "%s\n", script.error().c_str());
            return 2;
        }
        script_ = std::make_unique<ScriptedInput>(std::move(script).value());
    }
    if (const std::filesystem::path settings = settings_dir(); !settings.empty() && !scripted()) {
        log::Config config;
        config.file = settings / "log.txt";
        if (Result<void> opened = log::configure(config); !opened) log::warn("{}", opened.error());
        log::info("{}", engine_version_text());
    }
    load_recent();
    if (!options_.project.empty() && !open_project(options_.project, options_.scene) && scripted()) {
        std::fprintf(stderr, "%s\n", error_.c_str());
        return 1;
    }
    for (;;) {
        ++frame_;
        if (session_) {
            if (!project_frame()) break;
        } else {
            if (!window_ && !open_start_screen()) return 1;
            if (!start_frame()) break;
        }
        const bool script_done = !script_ || script_->finished();
        if (options_.frames && frame_ >= *options_.frames) {
            if (!script_done) {
                std::fprintf(stderr, "the script was not finished after %llu frames\n",
                             static_cast<unsigned long long>(frame_));
                exit_code_ = 3;
            }
            break;
        }
        if (script_ && script_done && !options_.frames) {
            if (options_.screenshot.empty()) break;
            options_.frames = frame_ + 1;  // one more for the screenshot
        }
        if (exit_code_ != 0) break;
    }
    return exit_code_;
}

// --- Project ---

bool App::open_project(const std::filesystem::path& dir, AssetId scene) {
    close_project();
    EditorSession::Config config;
    config.project_dir = dir;
    config.scene = scene;
    config.hidden_window = options_.hidden;
    config.one_step_per_frame = scripted();
    config.draw_every = scripted() ? options_.draw_every : 1;
    config.window_size = {static_cast<float>(options_.width), static_cast<float>(options_.height)};
    close_start_screen();
    Result<std::unique_ptr<EditorSession>> session = EditorSession::open(config);
    if (!session) {
        error_ = "The project could not be opened.\n" + session.error();
        log::warn("cannot open {}: {}", path_to_utf8(dir), session.error());
        return false;
    }
    error_.clear();
    session_ = std::move(session).value();
    Engine& engine = session_->engine();
    // These settings are for the game, not for the editor.
    engine.window().set_fullscreen(false);
    SDL_SetWindowResizable(engine.window().native(), true);
    const std::filesystem::path settings = settings_dir();
    imgui_ = std::make_unique<ImGuiLayer>(engine.window(), engine.renderer(),
                                          settings.empty() ? settings : settings / "layout.ini", fonts(),
                                          session_->project_is_3d());
    ui_ = std::make_unique<EditorUi>(*session_, settings);
    engine.set_event_hook([this](const SDL_Event& event) {
        imgui_->handle_event(event);
        return ui_->handle_event(event);
    });
    engine.set_overlay([this] {
        ui_->render_previews();
        imgui_->render();
    });
    remember(dir);
    return true;
}

void App::close_project() {
    if (!session_) return;
    session_->engine().set_event_hook({});
    session_->engine().set_overlay({});
    ui_.reset();
    imgui_.reset();
    session_.reset();
}

void App::run_script_step() {
    if (!script_) return;
    if (Result<void> done = script_->run_step(session_.get(), ui_.get()); !done) {
        std::fprintf(stderr, "%s\n", done.error().c_str());
        exit_code_ = 3;
    }
}

bool App::project_frame() {
    imgui_->begin_frame([this] {
        if (script_) script_->before_frame();
    });
    run_script_step();
    ui_->draw();
    imgui_->end_frame();
    if (options_.frames && frame_ == *options_.frames && !options_.screenshot.empty())
        session_->engine().request_screenshot(options_.screenshot);

    // frame() returns false when the user closes the window, which the user interface handles, or when the game quits.
    session_->engine().frame();
    session_->show_animation_frames(false);
    if (session_->playing() && session_->engine().state().quit) {
        if (Result<void> stopped = session_->stop(); !stopped) log::error("{}", stopped.error());
    }

    if (!graphics_working(session_->engine().renderer())) return graphics_lost();

    const EditorUi::Request request = ui_->take_request();
    switch (request.kind) {
    case EditorUi::Request::Kind::None: break;
    case EditorUi::Request::Kind::Quit: return false;
    case EditorUi::Request::Kind::CloseProject: close_project(); break;
    case EditorUi::Request::Kind::OpenProject: open_project(request.project, request.scene); break;
    }
    return true;
}

// The graphics card does not come back for this program. What was not saved goes into a file of its own.
bool App::graphics_lost() {
    std::string text = "The graphics card stopped working, for example because its driver was replaced or crashed. "
                       "The reason is in the log. Please start the editor again.";
    if (Result<void> stopped = session_->stop(); !stopped) log::error("{}", stopped.error());
    if (session_->document().dirty()) {
        const std::filesystem::path file = session_->engine().project().dir / "unsaved-scene.json";
        const Result<void> written = write_text(file, session_->document().to_json().dump(2) + "\n");
        text += written ? "\n\nThe changes to the scene are in " + path_to_utf8(file) + "."
                        : "\n\nThe changes to the scene could not be saved: " + written.error();
    }
    log::error("{}", text);
    if (!scripted() && !options_.hidden)
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Mazedorado Editor", text.c_str(), nullptr);
    exit_code_ = 4;
    return false;
}

// --- Start screen ---

bool App::open_start_screen() {
    WindowConfig config;
    config.title = "Mazedorado Editor";
    config.width = 900;
    config.height = 640;
    config.hidden = options_.hidden;
    Result<std::unique_ptr<Window>> window = Window::create(config);
    if (!window) {
        std::fprintf(stderr, "%s\n", window.error().c_str());
        return false;
    }
    window_ = std::move(window).value();
    RendererConfig renderer_config;
    renderer_config.virtual_width = config.width;
    renderer_config.virtual_height = config.height;
    Result<std::unique_ptr<Renderer2D>> renderer = create_renderer(*window_, renderer_config);
    if (!renderer) {
        std::fprintf(stderr, "%s\n", renderer.error().c_str());
        window_.reset();
        return false;
    }
    renderer_ = std::move(renderer).value();
    input_ = std::make_unique<Input>();
    imgui_ = std::make_unique<ImGuiLayer>(*window_, *renderer_, std::filesystem::path{}, fonts());
    browser_.open(FileBrowser::Mode::Folder, home_dir());
    find_projects();
    return true;
}

void App::close_start_screen() {
    if (!window_) return;
    imgui_.reset();
    input_.reset();
    renderer_.reset();
    window_.reset();
}

bool App::start_frame() {
    if (!window_->poll_events(*input_, [this](const SDL_Event& event) {
            imgui_->handle_event(event);
            return false;
        }))
        return false;
    imgui_->begin_frame([this] {
        if (script_) script_->before_frame();
    });
    run_script_step();
    draw_start_screen();
    imgui_->end_frame();
    renderer_->begin_frame({20, 22, 27, 255});
    imgui_->render();
    if (options_.frames && frame_ == *options_.frames && !options_.screenshot.empty()) {
        Result<Image> image = renderer_->read_pixels();
        Result<void> written =
            image ? write_png(image.value(), path_to_utf8(options_.screenshot)) : Error{image.error()};
        if (!written) {
            std::fprintf(stderr, "%s\n", written.error().c_str());
            exit_code_ = 1;
        }
    }
    renderer_->present();
    if (!open_next_.empty()) open_project(std::exchange(open_next_, {}), {});
    return !quit_;
}

void App::draw_start_screen() {
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {28.0f, 24.0f});
    ImGui::Begin("##start", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoDocking);
    ImGui::PopStyleVar();
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.8f);
    ImGui::TextUnformatted("Mazedorado Editor");
    ImGui::PopFont();
    ImGui::Spacing();
    if (!error_.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, {1.0f, 0.55f, 0.5f, 1.0f});
        ImGui::TextWrapped("%s", error_.c_str());
        ImGui::PopStyleColor();
        ImGui::Spacing();
    }
    const float unit = ImGui::GetFontSize();
    const auto tab = [&](const char* name) {
        const bool wanted = show_tab_ == name;
        if (wanted) show_tab_.clear();
        return ImGui::BeginTabItem(name, nullptr, wanted ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None);
    };
    if (ImGui::BeginTabBar("##tabs")) {
        if (tab("Open a project")) {
            ImGui::Spacing();
            if (recent_projects_.empty()) {
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted("New here?");
                if (!samples_.empty()) {
                    ImGui::SameLine();
                    if (ImGui::Button("Look at a sample")) show_tab_ = "Samples";
                }
                ImGui::SameLine();
                if (ImGui::Button("Make a new game")) show_tab_ = "New project";
            } else {
                ImGui::TextDisabled("Last projects");
                draw_project_list(recent_projects_, true);
            }
            ImGui::Spacing();
            ImGui::TextDisabled("Or choose the folder that contains project.json");
            browser_.draw(std::max(unit * 8.0f, ImGui::GetContentRegionAvail().y - unit * 5.5f));
            const bool ready = is_project(browser_.folder());
            ImGui::BeginDisabled(!ready);
            if (ImGui::Button("Open", {unit * 9.0f, 0.0f}) || (ready && browser_.activated()))
                open_next_ = browser_.folder();
            ImGui::EndDisabled();
            ImGui::EndTabItem();
        }
        if (tab("New project")) {
            ImGui::Spacing();
            ImGui::PushItemWidth(unit * 20.0f);
            ImGui::InputTextWithHint("Name", "My game", &new_project_.name);
            choose_dimension(new_project_);
            int size[2] = {new_project_.width, new_project_.height};
            if (ImGui::InputInt2("Screen size", size)) {
                new_project_.width = size[0];
                new_project_.height = size[1];
            }
            ImGui::PopItemWidth();
            ImGui::TextDisabled("A new folder is made in:");
            browser_.draw(std::max(unit * 8.0f, ImGui::GetContentRegionAvail().y - unit * 7.0f));
            new_project_.dir = browser_.folder() / path_from_utf8(project_slug(new_project_.name));
            ImGui::TextDisabled("%s", new_project_.name.empty() ? "" : path_to_utf8(new_project_.dir).c_str());
            ImGui::BeginDisabled(new_project_.name.empty());
            if (ImGui::Button("Create", {unit * 9.0f, 0.0f})) {
                if (Result<void> created = create_project(new_project_); created)
                    open_next_ = new_project_.dir;
                else
                    error_ = created.error();
            }
            ImGui::EndDisabled();
            ImGui::EndTabItem();
        }
        if (!samples_.empty() && tab("Samples")) {
            ImGui::Spacing();
            ImGui::PushTextWrapPos();
            ImGui::TextUnformatted("Finished games to look into. Press Play (F5) in the editor to try one.");
            ImGui::TextDisabled("To change one, copy its folder first, so that you can go back to the original.");
            ImGui::PopTextWrapPos();
            ImGui::Spacing();
            draw_project_list(samples_, false);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::End();
}

// One row for each: the name, and for recent projects the folder, shortened at its start.
void App::draw_project_list(const std::vector<ProjectEntry>& projects, bool recent) {
    const float unit = ImGui::GetFontSize();
    const float width = ImGui::GetContentRegionAvail().x, name_width = recent ? unit * 16.0f : width - unit * 6.0f;
    const auto shorten = [](const std::string& text, float room, bool at_start) {
        if (ImGui::CalcTextSize(text.c_str()).x <= room) return text;
        std::size_t low = 0, high = text.size();  // how many bytes are left out
        const auto cut = [&](std::size_t bytes) {
            const auto inside_letter = [&](std::size_t i) { return i < text.size() && (text[i] & 0xC0) == 0x80; };
            std::size_t at = at_start ? bytes : text.size() - bytes;
            while (inside_letter(at))
                at_start ? ++at : --at;
            return at_start ? "..." + text.substr(at) : text.substr(0, at) + "...";
        };
        while (low < high) {
            const std::size_t middle = (low + high) / 2;
            if (ImGui::CalcTextSize(cut(middle).c_str()).x <= room)
                high = middle;
            else
                low = middle + 1;
        }
        return cut(low);
    };
    std::optional<std::size_t> forget;
    for (std::size_t i = 0; i < projects.size(); ++i) {
        const ProjectEntry& project = projects[i];
        ImGui::PushID(static_cast<int>(i));
        const float left = ImGui::GetCursorPosX();
        const std::string path = path_to_utf8(project.dir);
        ImGui::BeginDisabled(!project.exists);
        if (ImGui::Selectable("##open", false, ImGuiSelectableFlags_AllowOverlap)) open_next_ = project.dir;
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("%s%s", path.c_str(), project.exists ? "" : "\nThis project is not there any more.");
        ImGui::SameLine(left + unit * 0.4f);
        const std::string name = shorten(project.name, name_width - unit, false);
        if (project.exists)
            ImGui::TextUnformatted(name.c_str());
        else
            ImGui::TextDisabled("%s", name.c_str());
        if (!recent) {
            ImGui::SameLine(left + name_width);
            ImGui::TextDisabled("%s", project.dimension == Dimension::Three ? "3D" : "2D");
        } else {
            const float room = width - name_width - unit * (project.exists ? 0.5f : 13.0f);
            ImGui::SameLine(left + name_width);
            ImGui::TextDisabled("%s", shorten(path, room, true).c_str());
            if (!project.exists) {
                ImGui::SameLine(left + width - unit * 12.5f);
                ImGui::TextDisabled("not found");
                ImGui::SameLine(left + width - unit * 6.5f);
                if (ImGui::SmallButton("Remove")) forget = i;
            }
        }
        ImGui::PopID();
    }
    if (!forget) return;
    recent_.erase(recent_.begin() + static_cast<std::ptrdiff_t>(*forget));  // in the same order as the projects
    save_recent();
    find_projects();
}

// --- Recent projects ---

void App::find_projects() {
    recent_projects_.clear();
    for (const std::string& path : recent_)
        recent_projects_.push_back(describe_project(path_from_utf8(path)));
    if (samples_.empty())
        if (const std::filesystem::path samples = find_samples(executable_dir()); !samples.empty())
            samples_ = projects_in(samples);
}

void App::load_recent() {
    const std::filesystem::path dir = settings_dir();
    std::error_code error;
    if (dir.empty() || !std::filesystem::exists(dir / "recent.json", error)) return;
    Result<std::string> text = read_text(dir / "recent.json");
    if (!text) return;
    Result<Json> json = parse_json(text.value(), "recent.json");
    if (!json || !json.value().is_array()) return;
    for (const Json& path : json.value())
        if (path.is_string() && !path.get_ref<const std::string&>().empty() && recent_.size() < kMaxRecent)
            recent_.push_back(path.get<std::string>());
}

void App::remember(const std::filesystem::path& dir) {
    std::error_code error;
    const std::string path = path_to_utf8(std::filesystem::absolute(dir, error).lexically_normal());
    std::erase(recent_, path);
    recent_.insert(recent_.begin(), path);
    if (recent_.size() > kMaxRecent) recent_.resize(kMaxRecent);
    save_recent();
}

void App::save_recent() const {
    const std::filesystem::path settings = settings_dir();
    if (settings.empty()) return;
    if (Result<void> written = write_text(settings / "recent.json", Json(recent_).dump(2)); !written)
        log::warn("the list of recent projects was not saved: {}", written.error());
}

}  // namespace maze::editor

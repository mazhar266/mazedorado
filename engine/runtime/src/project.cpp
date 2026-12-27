#include "maze/runtime/project.hpp"

#include <algorithm>
#include <format>
#include <optional>
#include <set>
#include <string_view>

#include "maze/platform/files.hpp"
#include "maze/runtime/systems3d.hpp"
#include "maze/scene/scene.hpp"

namespace maze {
namespace {

// Version 2 adds "dimension", "icon", "window.fit", "physics_3d" and "graphics". A 2D project without an icon is
// written as version 1.
constexpr int kProjectVersion = 1;
constexpr int kProjectVersionLatest = 2;
constexpr const char* kFileName = "project.json";

// Reads the keys of one JSON object. Keeps the first error; finish() also finds unknown keys.
class ObjectReader {
public:
    ObjectReader(const Json& j, std::string place) : json_(j), place_(std::move(place)) {
        if (!json_.is_object()) fail("", "expected an object");
    }

    void number(const char* key, float& out, double min, double max) {
        double value = out;
        number(key, value, min, max);
        out = static_cast<float>(value);
    }
    void number(const char* key, double& out, double min, double max) {
        const Json* value = find(key);
        if (!value) return;
        if (!value->is_number() || value->get<double>() < min || value->get<double>() > max)
            return fail(key, std::format("expected a number from {} to {}", min, max));
        out = value->get<double>();
    }
    void integer(const char* key, int& out, int min, int max) {
        const Json* value = find(key);
        if (!value) return;
        if (!value->is_number_integer() || value->get<double>() < min || value->get<double>() > max)
            return fail(key, std::format("expected an integer from {} to {}", min, max));
        out = value->get<int>();
    }
    void boolean(const char* key, bool& out) {
        const Json* value = find(key);
        if (!value) return;
        if (!value->is_boolean()) return fail(key, "expected true or false");
        out = value->get<bool>();
    }
    void string(const char* key, std::string& out) {
        const Json* value = find(key);
        if (!value) return;
        if (!value->is_string()) return fail(key, "expected a string");
        out = value->get<std::string>();
    }
    // Types that have their own from_json.
    template <class T> void value(const char* key, T& out) {
        const Json* j = find(key);
        if (!j) return;
        try {
            T parsed = out;
            from_json(*j, parsed);
            out = parsed;
        } catch (const std::exception& e) {
            std::string_view text = e.what();
            if (auto end = text.find("] "); end != std::string_view::npos) text.remove_prefix(end + 2);
            fail(key, std::string(text));
        }
    }
    void required(const char* key) {
        if (json_.is_object() && !json_.contains(key)) fail(key, "is missing");
    }
    template <class F> void object(const char* key, F&& read) {
        if (const Json* j = find(key)) {
            ObjectReader child(*j, place_ + key + ".");
            read(child);
            if (std::optional<std::string> error = child.finish(); error && !error_) error_ = error;
        }
    }
    const Json* find(const char* key) {
        if (!json_.is_object()) return nullptr;
        known_.insert(key);
        const auto it = json_.find(key);
        return it == json_.end() ? nullptr : &*it;
    }
    void fail(const char* key, const std::string& what) {
        if (!error_) error_ = std::format("{}{}: {}", place_, key, what);
    }
    std::optional<std::string> finish() {
        if (error_ || !json_.is_object()) return error_;
        for (const auto& [key, value] : json_.items())
            if (!known_.contains(key)) fail(key.c_str(), "unknown key");
        return error_;
    }

private:
    const Json& json_;
    std::string place_;
    std::set<std::string, std::less<>> known_;
    std::optional<std::string> error_;
};

bool is_id(std::string_view text) {
    return !text.empty() && text.size() <= 64 && std::all_of(text.begin(), text.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
    });
}

bool is_folder_name(std::string_view text) {
    return !text.empty() && text.size() <= 64 && text.front() != '.' && text.back() != '.' && text.back() != ' ' &&
           text.find_first_of("/\\:*?\"<>|") == std::string_view::npos &&
           std::none_of(text.begin(), text.end(), [](char c) { return static_cast<unsigned char>(c) < 32; });
}

}  // namespace

Result<Project> Project::load(const std::filesystem::path& dir) {
    Result<std::string> text = read_text(dir / kFileName);
    if (!text) return Error{text.error()};
    Result<Json> parsed = parse_json(text.value(), kFileName);
    if (!parsed) return Error{parsed.error()};

    Project p;
    p.dir = dir;
    ObjectReader r(parsed.value(), "");
    for (const char* key : {"version", "name", "id", "start_scene"})
        r.required(key);
    const Json* version = r.find("version");
    if (version && *version == kProjectVersionLatest) {
        r.required("dimension");
        if (const Json* dimension = r.find("dimension")) {
            if (*dimension == to_string(Dimension::Three))
                p.dimension = Dimension::Three;
            else if (*dimension != to_string(Dimension::Two))
                r.fail("dimension", "expected \"2d\" or \"3d\"");
        }
        r.string("icon", p.icon);
        if (p.dimension == Dimension::Three) {
            r.object("physics_3d", [&](ObjectReader& o) { o.value("gravity", p.gravity_3d); });
            if (const Json* graphics = r.find("graphics")) {
                if (const Result<void> valid = check_graphics_settings(*graphics); !valid)
                    r.fail("graphics", valid.error());
                else
                    p.graphics_3d = *graphics;
            }
        } else {
            for (const char* key : {"physics_3d", "graphics"})
                if (r.find(key)) r.fail(key, "needs \"dimension\": \"3d\"");
        }
    } else if (version && *version != kProjectVersion) {
        r.fail("version", std::format("must be {} or {}", kProjectVersion, kProjectVersionLatest));
    } else {
        for (const char* key : {"dimension", "icon", "physics_3d", "graphics"})
            if (r.find(key)) r.fail(key, "needs \"version\": 2");
    }
    r.string("name", p.name);
    r.string("id", p.id);
    if (!is_id(p.id)) r.fail("id", "must have 1 to 64 characters from a-z 0-9 _ -");
    r.string("organization", p.organization);
    if (!is_folder_name(p.organization)) r.fail("organization", "cannot be used as a folder name");
    r.object("window", [&](ObjectReader& w) {
        w.integer("width", p.window.width, 1, 16384);
        w.integer("height", p.window.height, 1, 16384);
        w.number("scale", p.window.scale, 0.01, 100.0);
        w.boolean("resizable", p.window.resizable);
        w.boolean("fullscreen", p.window.fullscreen);
        w.boolean("vsync", p.window.vsync);
        std::string fit = "bars";
        w.string("fit", fit);
        if (w.find("fit") && version && *version == kProjectVersion)
            w.fail("fit", "needs \"version\": 2");
        else if (fit == "expand" && p.dimension != Dimension::Three)
            w.fail("fit", "\"expand\" needs \"dimension\": \"3d\"");
        else if (fit == "expand")
            p.window.fit = ScreenFit::Expand;
        else if (fit != "bars")
            w.fail("fit", "expected \"bars\" or \"expand\"");
    });
    r.value("clear_color", p.clear_color);
    r.number("steps_per_second", p.step_hz, 1.0, 1000.0);
    r.string("assets", p.asset_manifest);
    r.value("start_scene", p.start_scene);
    if (p.start_scene.empty()) r.fail("start_scene", "must be the asset ID of a scene");
    r.value("startup_script", p.startup_script);
    r.object("physics", [&](ObjectReader& o) {
        o.value("gravity", p.physics.gravity);
        o.number("units_per_meter", p.physics.units_per_meter, 0.001, 1e6);
        o.integer("substeps", p.physics.substeps, 1, 64);
    });
    r.object("audio", [&](ObjectReader& o) {
        o.number("master_volume", p.audio.master_volume, 0.0, 1.0);
        o.number("sfx_volume", p.audio.sfx_volume, 0.0, 1.0);
        o.number("music_volume", p.audio.music_volume, 0.0, 1.0);
        o.integer("max_voices", p.audio.max_voices, 1, 1024);
    });
    if (const Json* input = r.find("input")) {
        Result<InputMap> map = InputMap::from_json(*input);
        if (!map) return Error{std::format("{}: {}", kFileName, map.error())};
        p.input = std::move(map).value();
    }
    if (std::optional<std::string> error = r.finish()) return Error{std::format("{}: {}", kFileName, *error)};
    return p;
}

Json Project::to_json() const {
    Json j = {
        {"version", kProjectVersion},
        {"name", name},
        {"id", id},
        {"organization", organization},
        {"window",
         {{"width", window.width},
          {"height", window.height},
          {"scale", shortest_double(window.scale)},
          {"resizable", window.resizable},
          {"fullscreen", window.fullscreen},
          {"vsync", window.vsync}}},
        {"clear_color", clear_color},
        {"steps_per_second", step_hz},
        {"assets", asset_manifest},
        {"start_scene", start_scene},
        {"physics",
         {{"gravity", physics.gravity},
          {"units_per_meter", shortest_double(physics.units_per_meter)},
          {"substeps", physics.substeps}}},
        {"audio",
         {{"master_volume", shortest_double(audio.master_volume)},
          {"sfx_volume", shortest_double(audio.sfx_volume)},
          {"music_volume", shortest_double(audio.music_volume)},
          {"max_voices", audio.max_voices}}},
        {"input", input.to_json()},
    };
    if (dimension == Dimension::Three || !icon.empty()) {
        j["version"] = kProjectVersionLatest;
        j["dimension"] = to_string(dimension);
    }
    if (!icon.empty()) j["icon"] = icon;
    if (dimension == Dimension::Three) {
        if (window.fit == ScreenFit::Expand) j["window"]["fit"] = "expand";
        j["physics_3d"] = {{"gravity", gravity_3d}};
        if (!graphics_3d.empty()) j["graphics"] = graphics_3d;
    }
    if (!startup_script.empty()) j["startup_script"] = startup_script;
    return j;
}

Result<void> Project::save() const { return write_text(dir / kFileName, format_json(to_json())); }

}  // namespace maze

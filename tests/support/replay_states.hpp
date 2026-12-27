#pragma once
// Plays a project with recorded input and notes everything that must not depend on drawing.
#include <doctest/doctest.h>

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

#include "maze/core/log.hpp"
#include "maze/platform/input.hpp"
#include "maze/runtime/engine.hpp"
#include "maze/scene/scene_manager.hpp"
#include "maze/script/script_system.hpp"

struct ReplayStates {
    std::vector<std::string> frames;  // all entities, the scene, loading and the views
    std::vector<std::string> log;
    std::uint64_t script_errors = 0;
};

inline ReplayStates replay_states(const std::filesystem::path& project, const maze::Json& input, int frames,
                                  std::uint64_t draw_every) {
    using namespace maze;
    (void)log::configure({.level = log::Level::Info, .console = false});
    const std::size_t old = log::recent().size();
    EngineConfig config;
    config.project_dir = project;
    config.hidden_window = true;
    config.one_step_per_frame = true;
    config.hot_reload = false;
    config.draw_every = draw_every;
    auto created = Engine::create(config);
    REQUIRE_MESSAGE(created.ok(), (created.ok() ? std::string() : created.error()));
    Engine& engine = *created.value();

    ReplayStates result;
    for (int frame = 0; frame < frames; ++frame) {
        for (const Json& entry : input) {
            if (entry["frame"] != frame) continue;
            if (entry.contains("mouse"))
                engine.input().simulate_mouse({entry["mouse"][0], entry["mouse"][1]});
            else
                REQUIRE(engine.input().simulate(entry["binding"].get<std::string>(), entry["value"]).ok());
        }
        REQUIRE(engine.frame());
        const RuntimeState& state = engine.state();
        const CameraView& view = state.view;
        Json j = {{"scene", engine.scenes().current().str()},
                  {"loading", engine.scenes().loading()},
                  {"paused", state.paused},
                  {"time", state.time},
                  {"view", {view.center.x, view.center.y, view.zoom, view.viewport.x, view.viewport.y}},
                  {"entities", engine.scenes().save_document()}};
        if (state.view_3d) j["view_3d"] = {state.view_3d->view.m, state.view_3d->projection.m};
        result.frames.push_back(j.dump());
    }
    result.script_errors = engine.scripts().error_count();
    created.value().reset();
    const auto messages = log::recent();
    REQUIRE(messages.size() < 1000);  // older ones may be dropped otherwise
    for (std::size_t i = old; i < messages.size(); ++i)
        result.log.push_back(messages[i].text);
    return result;
}

inline void check_same_states(const ReplayStates& a, const ReplayStates& b) {
    CHECK(a.log == b.log);
    REQUIRE(a.frames.size() == b.frames.size());
    for (std::size_t i = 0; i < a.frames.size(); ++i) {
        if (a.frames[i] == b.frames[i]) continue;
        const std::size_t at = static_cast<std::size_t>(
            std::mismatch(a.frames[i].begin(), a.frames[i].end(), b.frames[i].begin(), b.frames[i].end()).first -
            a.frames[i].begin());
        const std::size_t from = at < 100 ? 0 : at - 100;
        FAIL("frame " << i << " differs:\n" << a.frames[i].substr(from, 200) << "\n" << b.frames[i].substr(from, 200));
    }
}

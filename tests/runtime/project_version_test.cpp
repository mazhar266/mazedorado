// Version 2 of project.json.
#include <doctest/doctest.h>

#include "../support/temp_dir.hpp"
#include "maze/runtime/project.hpp"

using namespace maze;

namespace {
Result<Project> load(const TempDir& dir, std::string_view keys) {
    dir.write("project.json",
              R"({"name": "Game", "id": "game", "start_scene": "scenes/a", )" + std::string(keys) + "}");
    return Project::load(dir.path());
}
std::string error(const TempDir& dir, std::string_view keys) {
    const Result<Project> r = load(dir, keys);
    return r ? std::string() : r.error();
}
}  // namespace

TEST_CASE("a 3D project") {
    TempDir dir;
    const Result<Project> p = load(dir, R"("version": 2, "dimension": "3d", "physics_3d": {"gravity": [0, -1.62, 0]})");
    REQUIRE_MESSAGE(p.ok(), (p.ok() ? "" : p.error()));
    CHECK(p.value().dimension == Dimension::Three);
    CHECK(p.value().gravity_3d == Vec3{0, -1.62f, 0});
    REQUIRE(p.value().save().ok());
    const Result<Project> again = Project::load(dir.path());
    REQUIRE(again.ok());
    CHECK(again.value().to_json() == p.value().to_json());
    CHECK(again.value().to_json()["version"] == 2);
    CHECK(load(dir, R"("version": 2, "dimension": "3d")").value().gravity_3d == Vec3{0, -9.81f, 0});
}

TEST_CASE("a 2D project stays version 1") {
    TempDir dir;
    const Json saved = load(dir, R"("version": 2, "dimension": "2d")").value().to_json();
    CHECK(saved["version"] == 1);
    CHECK_FALSE(saved.contains("dimension"));
    CHECK_FALSE(saved.contains("physics_3d"));
}

TEST_CASE("a version 1 project gets no new keys, unless it becomes 3D") {
    TempDir dir;
    Project p = load(dir, R"("version": 1)").value();
    const Json saved = p.to_json();
    CHECK(saved["version"] == 1);
    for (const char* key : {"dimension", "physics_3d"})
        CHECK_FALSE(saved.contains(key));
    p.dimension = Dimension::Three;
    REQUIRE(p.save().ok());
    CHECK(Project::load(dir.path()).value().dimension == Dimension::Three);
    CHECK(p.to_json()["version"] == 2);
}

TEST_CASE("errors in version 2") {
    TempDir dir;
    CHECK(error(dir, R"("version": 3)") == "project.json: version: must be 1 or 2");
    CHECK(error(dir, R"("version": 2)") == "project.json: dimension: is missing");
    CHECK(error(dir, R"("version": 2, "dimension": "4d")") == "project.json: dimension: expected \"2d\" or \"3d\"");
    CHECK(error(dir, R"("version": 1, "dimension": "3d")") == "project.json: dimension: needs \"version\": 2");
    CHECK(error(dir, R"("version": 1, "physics_3d": {})") == "project.json: physics_3d: needs \"version\": 2");
    CHECK(error(dir, R"("version": 2, "dimension": "2d", "physics_3d": {})") ==
          "project.json: physics_3d: needs \"dimension\": \"3d\"");
    CHECK(error(dir, R"("version": 2, "dimension": "3d", "physics_3d": {"mass": 1})") ==
          "project.json: physics_3d.mass: unknown key");
}

TEST_CASE("a window that the screen fills") {
    TempDir dir;
    const Project p = load(dir, R"("version": 2, "dimension": "3d", "window": {"fit": "expand"})").value();
    CHECK(p.window.fit == ScreenFit::Expand);
    REQUIRE(p.save().ok());
    CHECK(Project::load(dir.path()).value().window.fit == ScreenFit::Expand);

    const Project bars = load(dir, R"("version": 2, "dimension": "3d", "window": {"fit": "bars"})").value();
    CHECK(bars.window.fit == ScreenFit::Bars);
    CHECK_FALSE(bars.to_json()["window"].contains("fit"));

    CHECK(error(dir, R"("version": 1, "window": {"fit": "bars"})") == "project.json: window.fit: needs \"version\": 2");
    CHECK(error(dir, R"("version": 2, "dimension": "2d", "window": {"fit": "expand"})") ==
          "project.json: window.fit: \"expand\" needs \"dimension\": \"3d\"");
    CHECK(error(dir, R"("version": 2, "dimension": "3d", "window": {"fit": "crop"})") ==
          "project.json: window.fit: expected \"bars\" or \"expand\"");
}

TEST_CASE("the icon of a project") {
    TempDir dir;
    CHECK(error(dir, R"("version": 1, "icon": "icon.png")") == "project.json: icon: needs \"version\": 2");
    for (const char* dimension : {"2d", "3d"}) {
        const Project p =
            load(dir, R"("version": 2, "icon": "icon.png", "dimension": ")" + std::string(dimension) + "\"").value();
        CHECK(p.icon == "icon.png");
        REQUIRE(p.save().ok());  // stays version 2, or the icon would be lost
        const Project again = Project::load(dir.path()).value();
        CHECK(again.icon == "icon.png");
        CHECK(again.dimension == p.dimension);
    }
}

// "graphics" in project.json.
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

TEST_CASE("graphics: is kept in 3D projects") {
    const TempDir dir;
    const Result<Project> p =
        load(dir, R"("version": 2, "dimension": "3d", "graphics": {"quality": "low", "bloom": 0.1})");
    REQUIRE_MESSAGE(p.ok(), (p.ok() ? "" : p.error()));
    const Json expected = {{"quality", "low"}, {"bloom", 0.1}};
    CHECK(p.value().graphics_3d == expected);
    REQUIRE(p.value().save().ok());
    CHECK(Project::load(dir.path()).value().graphics_3d == expected);
    // Nothing is written when nothing was set.
    CHECK_FALSE(load(dir, R"("version": 2, "dimension": "3d")").value().to_json().contains("graphics"));
}

TEST_CASE("graphics: every quality of the editor's list can be saved and loaded, with keys of the effects") {
    const TempDir dir;
    for (const char* quality : {"low", "medium", "high", "ultra"}) {
        CAPTURE(quality);
        Result<Project> p = load(dir, R"("version": 2, "dimension": "3d", "graphics": {"volumetric_fog": 1})");
        REQUIRE(p.ok());
        p.value().graphics_3d["quality"] = quality;
        REQUIRE(p.value().save().ok());
        const Result<Project> again = Project::load(dir.path());
        REQUIRE_MESSAGE(again.ok(), (again.ok() ? "" : again.error()));
        CHECK(again.value().graphics_3d == Json{{"quality", quality}, {"volumetric_fog", 1}});
    }
}

TEST_CASE("graphics: errors") {
    const TempDir dir;
    CHECK(error(dir, R"("version": 1, "graphics": {})") == "project.json: graphics: needs \"version\": 2");
    CHECK(error(dir, R"("version": 2, "dimension": "2d", "graphics": {})") ==
          "project.json: graphics: needs \"dimension\": \"3d\"");
    CHECK(error(dir, R"("version": 2, "dimension": "3d", "graphics": 3)") ==
          "project.json: graphics: must be an object");
#ifdef MAZE_ENABLE_3D
    CHECK(error(dir, R"("version": 2, "dimension": "3d", "graphics": {"glow": 1})") ==
          "project.json: graphics: glow: unknown key");
    CHECK(error(dir, R"("version": 2, "dimension": "3d", "graphics": {"quality": "best"})")
              .starts_with("project.json: graphics: quality: must be one of"));
#endif
}

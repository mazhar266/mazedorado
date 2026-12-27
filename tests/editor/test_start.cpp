// The start screen: last projects, samples, and what the package has beside the program.
#include "maze/platform/files.hpp"
#include "model/places.hpp"
#include "test_support.hpp"
#include "ui/app.hpp"

using namespace maze;
using namespace maze::editor;

namespace {

std::string text_of(const std::filesystem::path& file) {
    const Result<std::string> text = read_text(file);
    REQUIRE_OK(text);
    return text.value();
}

int start(const TempDir& dir, const std::string& steps) {
    AppOptions options;
    options.settings = dir.path() / "settings";
    options.script = dir.write("steps.json", steps);
    options.hidden = true;
    return App(options).run();
}

}  // namespace

TEST_CASE("samples and documentation are found beside the program and further up") {
    TempDir dir("places");
    const std::filesystem::path root = std::filesystem::absolute(dir.path()).lexically_normal();
    dir.write("samples/platformer/project.json", R"({"name": "Jump"})");
    dir.write("samples/snow/project.json", R"({"name": "Snow", "version": 2, "dimension": "3d"})");
    dir.write("samples/broken/project.json", "{");
    dir.write("samples/notes/readme.txt", "no project");
    dir.write("docs/editor.md", "");
    std::filesystem::create_directories(root / "build/release/bin");
    CHECK(find_samples(root) == root / "samples");
    CHECK(find_samples(root / "build/release/bin") == root / "samples");
    CHECK(find_docs(root / "build/release/bin") == root / "docs");

    const std::vector<ProjectEntry> found = projects_in(root / "samples");
    REQUIRE(found.size() == 3);
    CHECK(found[0].name == "Snow");
    CHECK(found[0].dimension == Dimension::Three);
    CHECK(found[1].name == "Jump");
    CHECK(found[2].name == "broken");
    CHECK_FALSE(describe_project(root / "gone").exists);
    CHECK(describe_project(root / "gone").name == "gone");
    CHECK(projects_in(root / "nothing").empty());
}

TEST_CASE("the start screen opens one of the last projects and forgets missing ones") {
    TempDir dir("recent");
    const std::filesystem::path root = std::filesystem::absolute(dir.path());
    const std::filesystem::path game = root / "একটি খেলা" / "game";
    REQUIRE_OK(create_project({game, "আমার খেলা", 320, 180}));
    const std::string gone = path_to_utf8(root / std::string(150, 'x') / "gone");
    dir.write("settings/recent.json", Json{gone, path_to_utf8(game)}.dump());

    // "Remove" in the first row, then the row that is left.
    CHECK(start(dir, R"([{"wait": 10}, {"mouse": [806, 124]}, {"wait": 2}, {"click": "left"}, {"wait": 4},
        {"mouse": [60, 124]}, {"wait": 2}, {"click": "left"}, {"wait": 12}, {"expect": {"entities": 1}}])") == 0);
    const Json recent = Json::parse(text_of(root / "settings/recent.json"));
    REQUIRE(recent.size() == 1);
    CHECK(recent[0] == path_to_utf8(game.lexically_normal()));
}

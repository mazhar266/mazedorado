#include <doctest/doctest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <format>
#include <stdexcept>
#include <thread>
#include <utility>

#include "../support/temp_dir.hpp"
#include "maze/assets/asset_manager.hpp"
#include "maze/core/log.hpp"

using namespace maze;

namespace {

struct TextFile {
    std::string text;
};
struct Number {
    int value = 0;
};
struct Pair {
    std::string main, other;
    AssetHandle<TextFile> child;
};

std::string to_string(const Bytes& bytes) { return {reinterpret_cast<const char*>(bytes.data()), bytes.size()}; }

struct Fixture {
    TempDir dir;
    JobSystem jobs{3};
    EventBus events;
    AssetManager assets{jobs, events};
    std::atomic<int> text_loads{0};
    std::vector<std::string> reloaded;
    Subscription on_reload = events.subscribe<AssetReloaded>(
        [this](const AssetReloaded& e) { reloaded.push_back(e.type + " " + e.id.str()); });

    Fixture() {
        REQUIRE(log::configure({.console = false}).ok());
        assets.register_type<TextFile>("text", [this](const AssetSource& s) -> Result<AssetFinish<TextFile>> {
            ++text_loads;
            const std::string text = to_string(s.data);
            if (text == "bad") return Error{"the text is bad"};
            if (text == "throw") throw std::runtime_error("thrown on the worker");
            return AssetFinish<TextFile>([text]() -> Result<std::shared_ptr<const TextFile>> {
                if (text == "bad finish") return Error{"finish failed"};
                return std::make_shared<const TextFile>(TextFile{text});
            });
        });
        assets.register_type<Number>("number", [](const AssetSource& s) -> Result<AssetFinish<Number>> {
            const int value = s.info.options.value("value", 0);
            return AssetFinish<Number>([value]() -> Result<std::shared_ptr<const Number>> {
                return std::make_shared<const Number>(Number{value});
            });
        });
        // Names a second file and a second asset, like a tilemap.
        assets.register_type<Pair>("pair", [this](const AssetSource& s) -> Result<AssetFinish<Pair>> {
            Result<Bytes> other = s.read_relative("../data/other.txt");
            if (!other) return Error{other.error()};
            const std::optional<AssetId> child = s.find_relative("../texts/a.txt");
            if (!child) return Error{"child is not in the manifest"};
            if (s.find_relative("../../outside") || s.read_relative("../../outside")) return Error{"left the folder"};
            return AssetFinish<Pair>([this, main = to_string(s.data), other = to_string(other.value()),
                                      child = *child]() -> Result<std::shared_ptr<const Pair>> {
                return std::make_shared<const Pair>(Pair{main, other, assets.load<TextFile>(child)});
            });
        });
        dir.write("texts/a.txt", "alpha");
        dir.write("texts/b.txt", "beta");
        dir.write("pairs/p.txt", "main");
        dir.write("data/other.txt", "other");
        dir.write("assets.json", R"({"version": 1, "assets": [
            {"id": "text/b", "type": "text", "path": "texts/b.txt"},
            {"id": "text/a", "type": "text", "path": "texts/a.txt"},
            {"id": "text/missing", "type": "text", "path": "texts/missing.txt"},
            {"id": "number/one", "type": "number", "path": "texts/a.txt", "options": {"value": 1}},
            {"id": "pair", "type": "pair", "path": "pairs/p.txt"}]})");
        const Result<void> opened = assets.open_manifest(dir.path(), "assets.json");
        REQUIRE_MESSAGE(opened.ok(), opened.error());
    }
    ~Fixture() { (void)log::configure({}); }

    static std::uint64_t mark() {
        const auto all = log::recent();
        return all.empty() ? 0 : all.back().sequence;
    }
    static int errors_since(std::uint64_t mark) {
        int count = 0;
        for (const auto& m : log::recent(mark))
            count += m.level == log::Level::Error;
        return count;
    }
    // Writes with a new time stamp and waits until the manager noticed.
    void change(std::string_view file, std::string_view text) {
        static int step = 0;
        dir.write(file, text);
        std::filesystem::last_write_time(dir / file,
                                         std::filesystem::file_time_type::clock::now() + std::chrono::seconds(++step));
    }
    template <class F> bool update_until(F&& done) {
        for (int i = 0; i < 400 && !done(); ++i) {
            assets.update();
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        return done();
    }
};

}  // namespace

TEST_CASE_FIXTURE(Fixture, "loading runs in the background") {
    const AssetHandle<TextFile> a = assets.load<TextFile>(AssetId("text/a"));
    CHECK(a.state() == AssetState::Loading);
    CHECK_FALSE(static_cast<bool>(a));
    CHECK(assets.pending() == 1);
    const AssetHandle<TextFile> same = assets.load<TextFile>(AssetId("text/a"));
    CHECK(update_until([&] { return static_cast<bool>(a); }));
    CHECK(a.state() == AssetState::Ready);
    CHECK(a->text == "alpha");
    CHECK(same.get() == a.get());
    CHECK(text_loads == 1);
    CHECK(assets.pending() == 0);
    CHECK(a.id() == AssetId("text/a"));
}

TEST_CASE_FIXTURE(Fixture, "load_now finishes only the asset that is asked for") {
    const auto b = assets.load<TextFile>(AssetId("text/b"));
    const auto a = assets.load_now<TextFile>(AssetId("text/a"));
    REQUIRE(a);
    CHECK(a->text == "alpha");
    CHECK(b.state() == AssetState::Loading);
    assets.wait_all();
    CHECK(b->text == "beta");
    CHECK(assets.load_now<Number>(AssetId("number/one"))->value == 1);
}

TEST_CASE_FIXTURE(Fixture, "errors are logged once") {
    const auto start = mark();
    for (int i = 0; i < 5; ++i) {
        CHECK(assets.load<TextFile>(AssetId("text/unknown")).state() == AssetState::Failed);
        CHECK(assets.load<TextFile>(AssetId("number/one")).state() == AssetState::Failed);
        CHECK(assets.load_now<TextFile>(AssetId("text/missing")).state() == AssetState::Failed);
    }
    CHECK(errors_since(start) == 3);
    CHECK(assets.preload(AssetId("text/unknown"))->error.find("not in the manifest") != std::string::npos);
    CHECK_FALSE(static_cast<bool>(assets.load<TextFile>(AssetId())));
    CHECK(assets.load_now<Number>(AssetId("number/one"))->value == 1);  // the right type still works
}

TEST_CASE_FIXTURE(Fixture, "loader failures and exceptions") {
    for (const char* text : {"bad", "throw", "bad finish"}) {
        CAPTURE(text);
        dir.write("texts/b.txt", text);
        const auto b = assets.load_now<TextFile>(AssetId("text/b"));
        CHECK(b.state() == AssetState::Failed);
        assets.remove_entry(AssetId("text/b")).ok();
        REQUIRE(assets.add_entry({AssetId("text/b"), "text", "texts/b.txt"}).ok());
    }
}

TEST_CASE_FIXTURE(Fixture, "an asset can use other files and assets") {
    const auto pair = assets.load<Pair>(AssetId("pair"));
    assets.wait_all();
    REQUIRE(pair);
    CHECK(pair->main == "main");
    CHECK(pair->other == "other");
    REQUIRE(pair->child);
    CHECK(pair->child->text == "alpha");
}

TEST_CASE_FIXTURE(Fixture, "unload_unused keeps what is referred to") {
    auto pair = assets.load<Pair>(AssetId("pair"));
    const auto b = assets.load_now<TextFile>(AssetId("text/b"));
    assets.wait_all();
    CHECK(text_loads == 2);
    assets.unload_unused();
    CHECK(assets.load<TextFile>(AssetId("text/a")));  // held by the pair
    pair = {};
    assets.unload_unused();  // the pair, and then its text
    CHECK(b->text == "beta");
    CHECK(assets.load<TextFile>(AssetId("text/a")).state() == AssetState::Loading);
    assets.wait_all();
    CHECK(text_loads == 3);
}

TEST_CASE_FIXTURE(Fixture, "hot reload replaces the data behind handles") {
    assets.set_hot_reload(true);
    const auto a = assets.load_now<TextFile>(AssetId("text/a"));
    const auto old = a.share();
    CHECK(a.version() == 0);
    change("texts/a.txt", "changed");
    REQUIRE(update_until([&] { return a.version() == 1; }));
    CHECK(a->text == "changed");
    CHECK(old->text == "alpha");
    CHECK(reloaded == std::vector<std::string>{"text text/a"});

    // A failed reload keeps the old data, and the next good version is used.
    const auto start = mark();
    change("texts/a.txt", "bad");
    REQUIRE(update_until([&] { return errors_since(start) == 1; }));
    CHECK(a.state() == AssetState::Ready);
    CHECK(a->text == "changed");
    CHECK(reloaded.size() == 1);
    change("texts/a.txt", "fixed");
    REQUIRE(update_until([&] { return a.version() == 2; }));
    CHECK(a->text == "fixed");

    // A deleted file changes nothing.
    std::filesystem::remove(dir / "texts/a.txt");
    std::this_thread::sleep_for(std::chrono::milliseconds(550));
    assets.update();
    assets.wait_all();
    CHECK(a->text == "fixed");
    CHECK(errors_since(start) == 1);
}

TEST_CASE_FIXTURE(Fixture, "hot reload watches extra files and failed assets") {
    assets.set_hot_reload(true);
    const auto pair = assets.load_now<Pair>(AssetId("pair"));
    const auto missing = assets.load_now<TextFile>(AssetId("text/missing"));
    CHECK(missing.state() == AssetState::Failed);
    change("data/other.txt", "other two");
    change("texts/missing.txt", "here now");
    REQUIRE(update_until([&] { return pair.version() == 1 && missing.state() == AssetState::Ready; }));
    CHECK(pair->other == "other two");
    CHECK(missing->text == "here now");
}

TEST_CASE_FIXTURE(Fixture, "no hot reload unless it is on") {
    const auto a = assets.load_now<TextFile>(AssetId("text/a"));
    change("texts/a.txt", "changed");
    std::this_thread::sleep_for(std::chrono::milliseconds(550));
    assets.update();
    assets.wait_all();
    CHECK(a->text == "alpha");
    assets.reload(AssetId("text/a"));
    assets.reload(AssetId("text/a"));  // while it is loading: once more
    assets.reload(AssetId("text/b"));  // not loaded: ignored
    assets.wait_all();
    CHECK(a->text == "changed");
    CHECK(a.version() == 2);
    CHECK(text_loads == 3);
}

TEST_CASE("the manifest is checked") {
    REQUIRE(log::configure({.console = false}).ok());
    TempDir dir;
    JobSystem jobs(1);
    EventBus events;
    AssetManager assets(jobs, events);
    assets.register_type<TextFile>("text",
                                   [](const AssetSource&) -> Result<AssetFinish<TextFile>> { return Error{""}; });
    const auto error = [&](const std::string& entries) {
        dir.write("assets.json", R"({"version": 1, "assets": [)" + entries + "]}");
        const Result<void> r = assets.open_manifest(dir.path(), "assets.json");
        return r ? std::string() : r.error();
    };
    CHECK(error("").empty());
    CHECK(error(R"({"id": "a", "type": "text", "path": "x/a.txt"})").empty());
    CHECK(error(R"({"id": "a", "type": "text", "path": "../a.txt"})").find("asset \"a\": path \"../a.txt\"") !=
          std::string::npos);
    CHECK(error(R"({"id": "a", "type": "text", "path": "1"}, {"id": "a", "type": "text", "path": "2"})")
              .find("listed twice") != std::string::npos);
    CHECK(error(R"({"id": "a", "type": "movie", "path": "1"})").find("unknown type \"movie\" (known: text)") !=
          std::string::npos);
    for (const char* bad :
         {R"({"id": "a", "type": "text", "path": "/etc/passwd"})",
          R"({"id": "a", "type": "text", "path": "x/../../a"})", R"({"id": "a", "type": "text", "path": "x\\a"})",
          R"({"id": "a", "type": "text", "path": "c:/a"})", R"({"id": "a", "type": "text", "path": ""})",
          R"({"id": "a", "type": "text", "path": "."})", R"({"id": "A B", "type": "text", "path": "1"})",
          R"({"id": "", "type": "text", "path": "1"})", R"({"id": "a", "type": "text"})",
          R"({"id": 1, "type": "text", "path": "1"})", "5", R"({"id": "a", "type": "text", "path": "1", "extra": 1})",
          R"({"id": "a", "type": "text", "path": "1", "options": 5})"}) {
        CAPTURE(bad);
        CHECK_FALSE(error(bad).empty());
        CHECK(assets.entries().size() == 1);  // the last good manifest stays
    }
    for (const char* bad : {"[]", "{", R"({"assets": []})", R"({"version": 2, "assets": []})", R"({"version": 1})",
                            R"({"version": 1, "assets": [], "x": 1})"}) {
        CAPTURE(bad);
        dir.write("assets.json", bad);
        CHECK_FALSE(assets.open_manifest(dir.path(), "assets.json").ok());
    }
    CHECK_FALSE(assets.open_manifest(dir.path(), "missing.json").ok());
    CHECK_FALSE(assets.open_manifest(dir.path(), "../assets.json").ok());

    std::error_code no_links;
    std::filesystem::create_directory_symlink(std::filesystem::temp_directory_path(), dir / "link", no_links);
    if (!no_links) CHECK_FALSE(error(R"({"id": "a", "type": "text", "path": "link/a.txt"})").empty());
    REQUIRE(log::configure({}).ok());
}

TEST_CASE_FIXTURE(Fixture, "editing the manifest") {
    CHECK(assets.entries("text").size() == 3);
    CHECK(assets.entries().front().id == AssetId("number/one"));
    CHECK(assets.find_by_path("texts/b.txt") == AssetId("text/b"));
    CHECK(assets.find_by_path("texts/../texts/./b.txt") == AssetId("text/b"));
    CHECK_FALSE(assets.find_by_path("nothing").has_value());
    CHECK(assets.load<TextFile>(AssetId("text/new")).state() == AssetState::Failed);

    REQUIRE(assets.add_entry({AssetId("text/new"), "text", "texts/a.txt"}).ok());
    CHECK_FALSE(assets.add_entry({AssetId("text/new"), "text", "texts/a.txt"}).ok());
    CHECK_FALSE(assets.add_entry({AssetId("text/out"), "text", "../a.txt"}).ok());
    CHECK(assets.load_now<TextFile>(AssetId("text/new"))->text == "alpha");
    REQUIRE(assets.remove_entry(AssetId("text/b")).ok());
    CHECK_FALSE(assets.remove_entry(AssetId("text/b")).ok());
    CHECK(assets.info(AssetId("text/b")) == nullptr);
    REQUIRE(assets.save_manifest().ok());

    AssetManager other(jobs, events);
    CHECK_FALSE(other.open_manifest(dir.path(), "assets.json").ok());  // types are not registered
    const std::string saved = dir.read("assets.json");
    REQUIRE(assets.open_manifest(dir.path(), "assets.json").ok());
    REQUIRE(assets.save_manifest().ok());
    CHECK(dir.read("assets.json") == saved);
    CHECK(assets.info(AssetId("number/one"))->options == Json{{"value", 1}});
    CHECK(assets.info(AssetId("text/new")) != nullptr);
}

TEST_CASE("destroying the manager waits for its jobs") {
    TempDir dir;
    dir.write("a", "x");
    dir.write("assets.json", R"({"version": 1, "assets": [{"id": "a", "type": "text", "path": "a"}]})");
    JobSystem jobs(1);
    EventBus events;
    std::atomic<bool> done{false};
    {
        AssetManager assets(jobs, events);
        assets.register_type<TextFile>("text", [&](const AssetSource&) -> Result<AssetFinish<TextFile>> {
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
            done = true;
            return Error{"never used"};
        });
        REQUIRE(assets.open_manifest(dir.path(), "assets.json").ok());
        assets.load<TextFile>(AssetId("a"));
    }
    CHECK(done);
}

TEST_CASE_FIXTURE(Fixture, "something else happens while all assets load") {
    std::vector<std::pair<std::size_t, std::size_t>> calls;
    const auto note = [&](std::size_t finished, std::size_t left) {
        calls.emplace_back(finished, left);
        return true;
    };
    CHECK(assets.wait_all(note));  // nothing to do
    CHECK(calls.empty());
    const auto pair = assets.load<Pair>(AssetId("pair"));  // asks for text/a
    const auto b = assets.load<TextFile>(AssetId("text/b"));
    CHECK(assets.wait_all(note));
    CHECK(pair->child->text == "alpha");
    CHECK(b->text == "beta");
    REQUIRE_FALSE(calls.empty());
    CHECK(calls.back() == std::pair<std::size_t, std::size_t>{3, 0});
    CHECK(std::ranges::all_of(calls, [](const auto& c) { return c.first + c.second == 2 || c.first + c.second == 3; }));
    CHECK(std::ranges::is_sorted(calls, {}, &std::pair<std::size_t, std::size_t>::first));
    CHECK(assets.wait_all({}));
}

TEST_CASE("who stops waiting for the assets does not wait for those that have not begun") {
    TempDir dir;
    std::string entries;
    for (int i = 0; i < 40; ++i) {
        dir.write(std::to_string(i), "x");
        entries += (i ? "," : "") + std::format(R"({{"id": "a{0}", "type": "text", "path": "{0}"}})", i);
    }
    dir.write("assets.json", R"({"version": 1, "assets": [)" + entries + "]}");
    JobSystem jobs(1);
    EventBus events;
    std::atomic<int> begun{0};
    {
        AssetManager assets(jobs, events);
        assets.register_type<TextFile>("text", [&](const AssetSource&) -> Result<AssetFinish<TextFile>> {
            ++begun;
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            return Error{"never used"};
        });
        REQUIRE(assets.open_manifest(dir.path(), "assets.json").ok());
        for (int i = 0; i < 40; ++i)
            assets.preload(AssetId("a" + std::to_string(i)));
        CHECK_FALSE(assets.wait_all([](std::size_t, std::size_t) { return false; }));
        CHECK(assets.pending() >= 39);
    }
    CHECK(begun < 30);
}

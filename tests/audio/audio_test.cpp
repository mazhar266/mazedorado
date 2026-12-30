#include <doctest/doctest.h>

#include <SDL3/SDL.h>

#include <chrono>
#include <cmath>
#include <filesystem>
#include <functional>
#include <limits>
#include <memory>
#include <string>
#include <thread>

#include "maze/audio/audio.hpp"
#include "maze/core/log.hpp"
#include "maze/ecs/component_registry.hpp"
#include "maze/ecs/components.hpp"
#include "maze/ecs/registry.hpp"

using namespace maze;

namespace {

using Clock = std::chrono::steady_clock;

Bytes wav(double seconds) {
    constexpr std::uint32_t kRate = 8000;
    const auto samples = static_cast<std::uint32_t>(seconds * kRate);
    Bytes out;
    const auto text = [&](const char* s) {
        for (int i = 0; i < 4; ++i)
            out.push_back(static_cast<std::byte>(s[i]));
    };
    const auto number = [&](std::uint32_t v, int bytes) {
        for (int i = 0; i < bytes; ++i)
            out.push_back(static_cast<std::byte>(v >> (8 * i)));
    };
    text("RIFF"), number(36 + samples * 2, 4), text("WAVE"), text("fmt "), number(16, 4), number(1, 2), number(1, 2);
    number(kRate, 4), number(kRate * 2, 4), number(2, 2), number(16, 2), text("data"), number(samples * 2, 4);
    for (std::uint32_t i = 0; i < samples; ++i) {
        number(static_cast<std::uint16_t>(static_cast<std::int16_t>(3000.0 * std::sin(i * 0.3))), 2);
    }
    return out;
}

struct Sounds {
    JobSystem jobs{1};
    EventBus events;
    Registry registry;
    std::unique_ptr<AudioSystem> audio;
    std::unique_ptr<AssetManager> assets = std::make_unique<AssetManager>(jobs, events);

    // Without a device when `driver` does not exist.
    explicit Sounds(const char* driver, const AudioConfig& config = {}) {
        SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, driver, SDL_HINT_OVERRIDE);
        audio = AudioSystem::create(config);
        audio->register_assets(*assets);
        const std::filesystem::path root = std::filesystem::absolute("audio_project");
        std::filesystem::create_directories(root);
        REQUIRE(write_bytes(root / "short.wav", wav(0.2)).ok());
        REQUIRE(write_bytes(root / "long.wav", wav(30.0)).ok());
        REQUIRE(write_bytes(root / "broken.wav", Bytes(50)).ok());
        for (const char* f : {"tone.ogg", "tone.mp3", "tone.flac"}) {
            std::filesystem::copy_file(std::filesystem::path(MAZE_TEST_DATA_DIR) / f, root / f,
                                       std::filesystem::copy_options::overwrite_existing);
        }
        REQUIRE(write_text(root / "assets.json", R"({"version":1,"assets":[
            {"id":"short","type":"sound","path":"short.wav"},
            {"id":"long","type":"sound","path":"long.wav","options":{"stream":true}},
            {"id":"other","type":"sound","path":"short.wav","options":{"stream":true}},
            {"id":"broken","type":"sound","path":"broken.wav"},
            {"id":"option","type":"sound","path":"tone.mp3","options":{"streem":true}},
            {"id":"ogg","type":"sound","path":"tone.ogg","options":{"stream":true}},
            {"id":"mp3","type":"sound","path":"tone.mp3"},
            {"id":"flac","type":"sound","path":"tone.flac"}]})")
                    .ok());
        REQUIRE(assets->open_manifest(root, "assets.json").ok());
        for (const char* id : {"short", "long", "other"})
            keep.push_back(assets->preload(AssetId(id)));
        assets->wait_all();
    }
    std::vector<std::shared_ptr<const AssetSlot>> keep;

    void frame() {
        assets->update();
        audio->update(registry);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    void run(double seconds) {
        const auto end = Clock::now() + std::chrono::duration<double>(seconds);
        do
            frame();
        while (Clock::now() < end);
    }
    // Seconds until `done`, at most 5.
    double until(const std::function<bool()>& done) {
        const auto start = Clock::now();
        const auto passed = [&] { return std::chrono::duration<double>(Clock::now() - start).count(); };
        while (!done() && passed() < 5.0)
            frame();
        return passed();
    }
};

const AssetId kShort{"short"}, kLong{"long"}, kOther{"other"};

}  // namespace

// Everything here must be the same with and without a device.
static void check_playback(const char* driver) {
    Sounds s(driver);
    AudioSystem& audio = *s.audio;

    SUBCASE("a voice ends by itself, after its length") {
        const VoiceId voice = audio.play(kShort);
        CHECK(voice != 0);
        CHECK(audio.playing(voice));
        const double seconds = s.until([&] { return !audio.playing(voice); });
        CHECK(seconds > 0.1);
        CHECK(seconds < 2.0);
        audio.stop(voice);
        audio.set_volume(voice, 0.5f);
        CHECK_FALSE(audio.playing(voice));
    }
    SUBCASE("time before a sound starts is not taken from it") {
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        const VoiceId voice = audio.play(kShort);
        audio.update(s.registry);
        CHECK(audio.playing(voice));
        audio.stop(voice);
        audio.set_paused(true);
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        const VoiceId later = audio.play(kShort);
        audio.set_paused(false);
        audio.update(s.registry);
        CHECK(audio.playing(later));
    }
    SUBCASE("pitch changes the length") {
        PlayOptions fast;
        fast.pitch = 0.1f;  // 2 seconds
        const VoiceId voice = audio.play(kShort, fast);
        s.run(0.4);
        CHECK(audio.playing(voice));
        CHECK(s.until([&] { return !audio.playing(voice); }) < 4.0);
    }
    SUBCASE("pitch can be changed while a sound plays") {
        PlayOptions slow;
        slow.pitch = 0.1f;  // 2 seconds
        const VoiceId voice = audio.play(kShort, slow);
        s.run(0.3);
        REQUIRE(audio.playing(voice));
        audio.set_pitch(voice, 4.0f);  // the rest takes less than 0.05 seconds
        CHECK(s.until([&] { return !audio.playing(voice); }) < 1.0);
        audio.set_pitch(voice, 2.0f);  // over: ignored
        audio.set_pitch(0, 2.0f);
        slow.loop = true;
        const VoiceId loop = audio.play(kShort, slow);
        for (const float pitch : {0.0f, -1.0f, 1e9f, std::numeric_limits<float>::quiet_NaN(), 1.0f}) {
            audio.set_pitch(loop, pitch);
            s.run(0.05);
        }
        CHECK(audio.playing(loop));
    }
    SUBCASE("loops play until they are stopped") {
        PlayOptions loop;
        loop.loop = true;
        const VoiceId voice = audio.play(kShort, loop);
        s.run(0.6);
        CHECK(audio.playing(voice));
        audio.stop(voice);
        CHECK_FALSE(audio.playing(voice));
    }
    SUBCASE("a pause stops time, also for sounds that start during it") {
        const VoiceId before = audio.play(kShort);
        audio.set_paused(true);
        const VoiceId during = audio.play(kShort);
        s.run(0.6);
        CHECK(audio.playing(before));
        CHECK(audio.playing(during));
        audio.set_paused(false);
        CHECK(s.until([&] { return !audio.playing(before) && !audio.playing(during); }) < 2.0);
    }
    SUBCASE("every file format plays and ends") {
        for (const char* id : {"ogg", "mp3", "flac"}) {
            INFO(id);
            const VoiceId voice = audio.play(AssetId(id));       // not loaded yet: starts when it is
            CHECK(voice != 0);
            CHECK(s.until([&] { return !audio.playing(voice); }) < 3.0);
            CHECK(s.assets->preload(AssetId(id))->state == AssetState::Ready);
        }
    }
    SUBCASE("music") {
        CHECK(audio.music().empty());
        audio.play_music(kLong, 0.5f, 0.1f);
        CHECK(audio.music() == kLong);
        s.run(0.1);
        audio.play_music(kLong);                                 // nothing changes
        audio.stop_effects();
        CHECK(audio.music() == kLong);
        audio.play_music(kOther, 1.0f, 0.1f, false);
        CHECK(audio.music() == kOther);
        CHECK(s.until([&] { return audio.music().empty(); }) < 2.0);   // not a loop: it ends
        audio.play_music(kShort);
        s.run(0.5);
        CHECK(audio.music() == kShort);                          // a loop
        audio.stop_music(0.1f);
        CHECK(audio.music().empty());
        s.run(0.2);
        audio.play_music(kShort);
        audio.stop_music();
        CHECK(audio.music().empty());
    }
}

TEST_CASE("audio: playback with the dummy device") { check_playback("dummy"); }
TEST_CASE("audio: playback without any device") { check_playback("no-such-driver"); }

TEST_CASE("audio: many short frames without a device") {
    Sounds s("no-such-driver");
    // Very short time steps once made SDL_mixer write past a buffer; the address sanitizer sees that.
    for (const float pitch : {1.0f, 0.01f, 100.0f}) {
        PlayOptions options;
        options.pitch = pitch;
        const VoiceId voice = s.audio->play(kShort, options);
        for (int i = 0; i < 2000; ++i) {
            s.audio->update(s.registry);
            // Not sleep_for: Windows makes it at least a millisecond, which is neither short nor over in time.
            const auto next = std::chrono::steady_clock::now() + std::chrono::microseconds(i % 40);
            while (std::chrono::steady_clock::now() < next) {}
        }
        if (pitch != 1.0f) CHECK(s.audio->playing(voice) == (pitch < 1.0f));
        s.audio->stop(voice);
    }
}

TEST_CASE("audio: at most max_voices, the oldest effect gives way") {
    AudioConfig config;
    config.max_voices = 3;
    Sounds s("dummy", config);
    PlayOptions loop, music;
    loop.loop = true;
    music.bus = AudioBus::Music;
    const VoiceId a = s.audio->play(kLong, loop), b = s.audio->play(kLong), c = s.audio->play(kLong);
    const VoiceId d = s.audio->play(kLong);
    CHECK(s.audio->playing(a));
    CHECK_FALSE(s.audio->playing(b));
    CHECK(s.audio->playing(c));
    CHECK(s.audio->playing(d));
    const VoiceId e = s.audio->play(kLong, loop), f = s.audio->play(kLong, music);
    CHECK_FALSE(s.audio->playing(c));
    CHECK_FALSE(s.audio->playing(d));
    CHECK(s.audio->play(kLong) == 0);  // only loops and music are left
    s.audio->stop_effects();
    CHECK_FALSE(s.audio->playing(a));
    CHECK_FALSE(s.audio->playing(e));
    CHECK(s.audio->playing(f));
}

TEST_CASE("audio: sources follow their entity") {
    Sounds s("dummy");
    const Entity e = s.registry.create();
    AudioSource source;
    source.sound = kShort;
    source.loop = true;
    s.registry.add<AudioSource>(e, source);
    s.audio->update(s.registry);
    // The source takes a voice: with a limit of 32, 31 more fit without replacing anything.
    std::vector<VoiceId> others;
    PlayOptions loop;
    loop.loop = true;
    for (int i = 0; i < 31; ++i)
        others.push_back(s.audio->play(kLong, loop));
    CHECK(others.back() != 0);
    CHECK(s.audio->play(kLong, loop) == 0);
    s.registry.get<AudioSource>(e).volume = 0.2f;
    s.audio->update(s.registry);
    CHECK(s.audio->play(kLong, loop) == 0);
    s.registry.destroy(e);
    s.audio->update(s.registry);
    CHECK(s.audio->play(kLong, loop) != 0);  // its voice is free again

    s.audio->stop_effects();
    const Entity quiet = s.registry.create();
    source.play_on_start = false;
    s.registry.add<AudioSource>(quiet, source);
    s.audio->update(s.registry);
    for (int i = 0; i < 32; ++i)
        CHECK(s.audio->play(kLong, loop) != 0);
}

TEST_CASE("audio: wrong assets and values") {
    Sounds s("dummy");
    CHECK(s.audio->play(AssetId{}) == 0);
    CHECK(s.audio->play(AssetId("not-in-the-manifest")) == 0);
    for (const char* id : {"broken", "option"}) {
        const VoiceId voice = s.audio->play(AssetId(id));
        CHECK(s.until([&] { return !s.audio->playing(voice); }) < 3.0);
        CHECK(s.assets->preload(AssetId(id))->state == AssetState::Failed);
    }
    s.audio->play_music(AssetId("broken"));
    CHECK(s.until([&] { return s.audio->music().empty(); }) < 3.0);
    s.audio->set_master_volume(7.0f);
    CHECK(s.audio->master_volume() == 1.0f);
    s.audio->set_bus_volume(AudioBus::Music, -1.0f);
    CHECK(s.audio->bus_volume(AudioBus::Music) == 0.0f);
    s.audio->set_bus_volume(AudioBus::Sfx, 0.25f);
    CHECK(s.audio->bus_volume(AudioBus::Sfx) == 0.25f);
    PlayOptions odd;
    odd.pitch = std::nanf("");
    odd.volume = std::nanf("");
    s.audio->play(kShort, odd);
    odd.pitch = 0.0f;
    s.audio->play(kShort, odd);
    s.run(0.05);
}

TEST_CASE("audio: destruction in any order, while sounds play") {
    {
        Sounds s("dummy");
        s.audio->play(kLong);
        s.audio->play_music(kLong);
        s.keep.clear();
        s.assets.reset();  // the sounds that play stay alive
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
    }
    {
        Sounds s("dummy");
        s.audio->play(kLong);
        s.audio.reset();
    }
}

TEST_CASE("audio: component defaults as documented") {
    ComponentRegistry components;
    register_audio_components(components);
    Registry registry;
    const Entity e = registry.create();
    const ComponentInfo* info = components.find("AudioSource");
    REQUIRE(info);
    REQUIRE(components.apply(registry, e, *info, Json::object()).ok());
    CHECK(components.save(registry, e, *info) ==
          Json::parse(R"({"sound":"","volume":1,"loop":false,"play_on_start":true,"bus":"sfx"})"));
    CHECK_FALSE(components.apply(registry, e, *info, {{"volume", 2}}).ok());
}

TEST_CASE("audio: distance and direction") {
    const AudioListener ears{{10, 2, 0}, {1, 0, 0}};
    const SoundRange range{2, 40};
    const auto at = [&](Vec3 offset) { return spatial_volume(ears, ears.position + offset, range); };
    CHECK(at({}).left == 1);
    CHECK(at({}).right == 1);
    CHECK(at({0, 0, -2}).left == 1);
    // In front, behind and above both ears hear the same, and less with the distance.
    float last = 1;
    for (const float d : {3.0f, 4.0f, 8.0f, 20.0f, 39.0f}) {
        for (const Vec3 way : {Vec3{0, 0, -d}, Vec3{0, 0, d}, Vec3{0, d, 0}}) {
            CHECK(at(way).left == doctest::Approx(at(way).right));
            CHECK(at(way).left < last);
        }
        last = at({0, 0, -d}).left;
        CHECK(last > 0);
    }
    CHECK(at({0, 0, -4}).left == doctest::Approx(0.5).epsilon(0.01));
    CHECK(at({0, 0, -40}).left == 0);
    CHECK(at({500, 0, 0}).right == 0);
    // Right and left.
    CHECK(at({2, 0, 0}).right == 1);
    CHECK(at({2, 0, 0}).left == doctest::Approx(0.5));
    CHECK(at({-2, 0, 0}).left == 1);
    CHECK(at({-2, 0, 0}).right == doctest::Approx(0.5));
    CHECK(at({0.2f, 0, 0}).left > 0.9);  // no jump when it passes through the head
    // Strange values.
    CHECK(at({std::nanf(""), 0, 0}).left == 0);
    CHECK(spatial_volume(ears, ears.position, {0, 0}).left == 1);
    CHECK(spatial_volume(ears, {}, {5, 1}).left == 0);
}

TEST_CASE("audio: sounds with a place") {
    for (const char* driver : {"dummy", "no-such-driver"}) {
        Sounds s(driver);
        AudioSystem& audio = *s.audio;
        PlayOptions options;
        options.position = Vec3{10, 0, 0};
        const VoiceId voice = audio.play(kLong, options), plain = audio.play(kLong);
        CHECK(audio.stereo_volume(voice).left == 1);  // nobody listens
        audio.set_listener(AudioListener{});
        s.frame();
        CHECK(audio.stereo_volume(voice).right > 0);
        CHECK(audio.stereo_volume(voice).right < 0.2f);
        CHECK(audio.stereo_volume(voice).left < audio.stereo_volume(voice).right);
        CHECK(audio.stereo_volume(plain).left == 1);
        audio.set_position(voice, {0, 0, -1});
        CHECK(audio.stereo_volume(voice).left == 1);
        audio.set_position(plain, {60, 0, 0});
        CHECK(audio.stereo_volume(plain).right == 0);
        CHECK(audio.playing(plain));  // it goes on where nobody hears it
        audio.set_listener(AudioListener{{60, 0, 0}, {0, 0, -1}});
        s.frame();
        CHECK(audio.stereo_volume(plain).right == 1);
        CHECK(audio.stereo_volume(voice).right == 0);
        audio.set_position(12345, {});

        // An AudioSource below a parent, which moves.
        const Entity car = s.registry.create(), horn = s.registry.create();
        s.registry.add<Transform>(car, {{60, 0, 0}, {}, {1, 1, 1}});
        s.registry.add<Transform>(horn, {{0, 0, -3}, {}, {1, 1, 1}});
        REQUIRE(s.registry.set_parent(horn, car).ok());
        AudioSource source;
        source.sound = kLong;
        s.registry.add<AudioSource>(horn, source);
        s.registry.add<SpatialSound>(horn, {1, 20});
        s.frame();
        const VoiceId heard = plain + 1;
        CHECK(audio.playing(heard));
        const StereoVolume before = audio.stereo_volume(heard);
        CHECK(before.right > before.left);
        s.registry.get<Transform>(car).position.x = 72;
        s.frame();
        CHECK(audio.stereo_volume(heard).right < before.right);
        s.registry.remove<SpatialSound>(horn);
        s.frame();
        CHECK(audio.stereo_volume(heard).left == 1);
        s.registry.destroy(car);
        s.frame();
        CHECK_FALSE(audio.playing(heard));
        audio.set_listener(std::nullopt);
        s.frame();
        CHECK(audio.stereo_volume(voice).left == 1);
    }
}

TEST_CASE("audio: how loud a voice is, by the time of the game") {
    // Half a second loud, half a second half as loud, half a second silent, and again loud for a moment.
    const auto speech = [] {
        Bytes out = wav(2);
        for (std::size_t i = 0; i < 16000; ++i) {
            const double t = static_cast<double>(i) / 8000, part = t < 0.5   ? 1
                                                                   : t < 1   ? 0.5
                                                                   : t < 1.5 ? 0
                                                                   : t < 1.6 ? 1
                                                                             : 0;
            const auto v = static_cast<std::uint16_t>(
                static_cast<std::int16_t>(20000 * part * std::sin(static_cast<double>(i) * 0.9)));
            out[44 + 2 * i] = static_cast<std::byte>(v);
            out[45 + 2 * i] = static_cast<std::byte>(v >> 8);
        }
        return out;
    }();
    for (const char* driver : {"dummy", "no-such-driver"}) {
        CAPTURE(driver);
        Sounds s(driver);
        REQUIRE(write_bytes(std::filesystem::absolute("audio_project") / "speech.wav", speech).ok());
        const AssetId id("sounds/speech");
        REQUIRE(s.assets->add_entry({id, "sound", "speech.wav", Json::object()}).ok());
        const auto keep = s.assets->preload(id);
        s.assets->wait_all();
        AudioSystem& audio = *s.audio;
        CHECK_FALSE(audio.level(0));
        CHECK_FALSE(audio.level(5));

        PlayOptions quiet;
        quiet.volume = 0;  // does not count
        const VoiceId voice = audio.play(id, quiet), fast = audio.play(id, {.pitch = 2}),
                      loop = audio.play(id, {.loop = true});
        REQUIRE(voice != 0);
        const auto at = [&](double seconds) { audio.advance(seconds); };
        at(0.2);
        CHECK(*audio.level(voice) == doctest::Approx(1).epsilon(0.03));
        CHECK(*audio.level(voice, 0.5f) == doctest::Approx(0.5).epsilon(0.03));
        CHECK(*audio.level(fast) == doctest::Approx(1).epsilon(0.03));
        at(0.5);
        CHECK(*audio.level(voice) == doctest::Approx(0.5).epsilon(0.03));
        CHECK(*audio.level(fast) < 0.1f);  // at 1.4 seconds
        at(0.5);
        CHECK(*audio.level(voice) == 0);
        CHECK_FALSE(audio.level(fast));  // is over
        // Without `advance`, as in a pause, nothing changes, however long it really takes.
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        audio.update(s.registry);
        CHECK(*audio.level(voice) == 0);
        audio.set_pitch(voice, 3);
        at(0.12);  // to 1.56 seconds
        CHECK(*audio.level(voice) == doctest::Approx(1).epsilon(0.1));
        at(1);
        CHECK_FALSE(audio.level(voice));
        CHECK(*audio.level(loop) == doctest::Approx(1).epsilon(0.1));  // at 2.32, from the start again
        audio.stop(loop);
        CHECK_FALSE(audio.level(loop));
        const VoiceId other = audio.play(id);
        CHECK(audio.level(other));
        audio.stop_effects();
        CHECK_FALSE(audio.level(other));
    }
}

TEST_CASE("audio: SpatialSound defaults as documented") {
    ComponentRegistry components;
    register_audio_components(components);
    Registry registry;
    const Entity e = registry.create();
    const ComponentInfo* info = components.find("SpatialSound");
    REQUIRE(info);
    CHECK(info->only_in == Dimension::Three);
    CHECK(info->since == 2);
    REQUIRE(components.apply(registry, e, *info, Json::object()).ok());
    CHECK(components.save(registry, e, *info) == Json::parse(R"({"min_distance":1,"max_distance":50})"));
    CHECK_FALSE(components.apply(registry, e, *info, {{"min_distance", 0}}).ok());
}

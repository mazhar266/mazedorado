#pragma once
// Sounds and music. Main thread only. Without an audio device everything still works, silently.
#include <cstdint>
#include <memory>
#include <optional>
#include <string>

#include "maze/assets/asset_manager.hpp"
#include "maze/core/asset_id.hpp"
#include "maze/core/math.hpp"

namespace maze {

class ComponentRegistry;
class Registry;

enum class AudioBus { Sfx, Music };

// Manifest type "sound", for effects and music. Option "stream": true decodes while playing, for long files.
class Sound;

struct AudioSource {
    AssetId sound;
    float volume = 1.0f;                 // 0..1
    bool loop = false;
    bool play_on_start = true;
    AudioBus bus = AudioBus::Sfx;
    bool operator==(const AudioSource&) const = default;
};

// How a sound with a place is heard. Up to min_distance it has its full volume, then the volume falls with the distance,
// as in reality, and it reaches 0 at max_distance. Metres.
struct SoundRange {
    float min_distance = 1.0f;
    float max_distance = 50.0f;
    bool operator==(const SoundRange&) const = default;
};

// For 3D scenes: the AudioSource of the same entity is heard from the place of the entity.
struct SpatialSound {
    float min_distance = 1.0f;
    float max_distance = 50.0f;
    bool operator==(const SpatialSound&) const = default;
};

// The ears, in the world. With a 3D camera: its place and its right side.
struct AudioListener {
    Vec3 position;
    Vec3 right{1.0f, 0.0f, 0.0f};  // length 1
    bool operator==(const AudioListener&) const = default;
};

// How loud a sound at `source` is in each ear, 0 to 1. The far ear always gets a part of it, and very close to the
// listener both get the same.
struct StereoVolume {
    float left = 1.0f;
    float right = 1.0f;
};
StereoVolume spatial_volume(const AudioListener& listener, Vec3 source, const SoundRange& range);

struct AudioConfig {
    float master_volume = 1.0f;
    float sfx_volume = 1.0f;
    float music_volume = 1.0f;
    int max_voices = 32;  // a new sound replaces the oldest effect that does not loop
};

using VoiceId = std::uint64_t;  // 0: nothing was played

struct PlayOptions {
    float volume = 1.0f;
    float pitch = 1.0f;  // 2: twice as fast and one octave higher; at least 0.02 to 0.1, by file
    bool loop = false;
    AudioBus bus = AudioBus::Sfx;
    std::optional<Vec3> position = {};  // heard from this place in the world, as soon as there is a listener
    SoundRange range = {};
};

class AudioSystem {
public:
    static std::unique_ptr<AudioSystem> create(const AudioConfig& config);  // logs a warning when there is no device
    ~AudioSystem();
    AudioSystem(const AudioSystem&) = delete;
    AudioSystem& operator=(const AudioSystem&) = delete;

    void register_assets(AssetManager& assets);

    VoiceId play(AssetId sound, const PlayOptions& options = {});
    void stop(VoiceId voice);  // finished or unknown voices are ignored
    void set_volume(VoiceId voice, float volume);
    void set_pitch(VoiceId voice, float pitch);  // while it plays, for engines; the limits of PlayOptions::pitch
    void set_position(VoiceId voice, Vec3 position);  // also for a voice that had none
    bool playing(VoiceId voice) const;
    StereoVolume stereo_volume(VoiceId voice) const;  // what its position does to it now
    // How loud the recording is where the voice is now, or `ahead` seconds later: 1 is its loudest moment, 0 silence.
    // Volume, position and the device do not count: the answer comes from the file and from the time that `advance` was
    // told since play(), so it is the same in every run. Nothing for voices that were stopped, have ended or do not
    // exist. The first question about a sound decodes all of it, a few milliseconds for a sentence.
    std::optional<float> level(VoiceId voice, float ahead = 0.0f) const;
    void advance(double seconds);  // game time, once per step; not while it is paused
    void stop_effects();  // all voices on the sfx bus; the runtime calls it on a scene switch

    // One music track at a time; it continues across scenes. Playing the current track again does nothing.
    void play_music(AssetId sound, float volume = 1.0f, float fade_seconds = 0.0f, bool loop = true);
    void stop_music(float fade_seconds = 0.0f);
    AssetId music() const;  // empty when none

    void set_master_volume(float volume);
    void set_bus_volume(AudioBus bus, float volume);
    float master_volume() const;
    float bus_volume(AudioBus bus) const;

    // For sounds with a position; nothing: they sound like all others. Heard from the next update on.
    void set_listener(const std::optional<AudioListener>& listener);

    void set_paused(bool paused);  // everything
    // Once per frame: starts AudioSource components it has not seen, stops those whose entity is gone,
    // and moves the sounds that have a place.
    void update(Registry& registry);

private:
    AudioSystem();
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

void register_audio_components(ComponentRegistry& components);

}  // namespace maze

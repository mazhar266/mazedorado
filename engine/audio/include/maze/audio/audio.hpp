#pragma once
// Sounds and music. Main thread only. Without an audio device everything still works, silently.
#include <cstdint>
#include <memory>
#include <string>

#include "maze/assets/asset_manager.hpp"
#include "maze/core/asset_id.hpp"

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

struct AudioConfig {
    float master_volume = 1.0f;
    float sfx_volume = 1.0f;
    float music_volume = 1.0f;
    int max_voices = 32;                 // a new sound replaces the oldest effect that does not loop
};

using VoiceId = std::uint64_t;           // 0: nothing was played

struct PlayOptions {
    float volume = 1.0f;
    float pitch = 1.0f;                  // 2: twice as fast and one octave higher; at least 0.02 to 0.1, by file
    bool loop = false;
    AudioBus bus = AudioBus::Sfx;
};

class AudioSystem {
public:
    static std::unique_ptr<AudioSystem> create(const AudioConfig& config);   // logs a warning when there is no device
    ~AudioSystem();
    AudioSystem(const AudioSystem&) = delete;
    AudioSystem& operator=(const AudioSystem&) = delete;

    void register_assets(AssetManager& assets);

    VoiceId play(AssetId sound, const PlayOptions& options = {});
    void stop(VoiceId voice);            // finished or unknown voices are ignored
    void set_volume(VoiceId voice, float volume);
    bool playing(VoiceId voice) const;
    void stop_effects();                 // all voices on the sfx bus; the runtime calls it on a scene switch

    // One music track at a time; it continues across scenes. Playing the current track again does nothing.
    void play_music(AssetId sound, float volume = 1.0f, float fade_seconds = 0.0f, bool loop = true);
    void stop_music(float fade_seconds = 0.0f);
    AssetId music() const;               // empty when none

    void set_master_volume(float volume);
    void set_bus_volume(AudioBus bus, float volume);
    float master_volume() const;
    float bus_volume(AudioBus bus) const;

    void set_paused(bool paused);        // everything
    // Once per frame: starts AudioSource components it has not seen, stops those whose entity is gone.
    void update(Registry& registry);

private:
    AudioSystem();
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

void register_audio_components(ComponentRegistry& components);

}  // namespace maze

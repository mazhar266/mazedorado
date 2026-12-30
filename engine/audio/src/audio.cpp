#include "maze/audio/audio.hpp"

#include <SDL3/SDL.h>
#include <SDL3_mixer/SDL_mixer.h>

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <utility>
#include <vector>

#include "maze/core/log.hpp"
#include "maze/core/profiler.hpp"
#include "maze/ecs/hierarchy.hpp"
#include "maze/ecs/registry.hpp"

namespace maze {

namespace {

// Keeps SDL_mixer running until the last sound is gone, whichever is destroyed first.
struct Library {
    Library() : started(MIX_Init()) {}
    ~Library() {
        if (started) MIX_Quit();
    }
    Library(const Library&) = delete;
    Library& operator=(const Library&) = delete;
    bool started;
};

struct TrackDelete {
    void operator()(MIX_Track* t) const { MIX_DestroyTrack(t); }
};
using TrackPtr = std::unique_ptr<MIX_Track, TrackDelete>;

// SDL keeps its error text per thread, and frees it by itself only for threads that SDL started.
void free_sdl_data_at_thread_end() {
    struct Cleanup {
        ~Cleanup() { SDL_CleanupTLS(); }
    };
    static thread_local Cleanup cleanup;
    static_cast<void>(cleanup);
}

float clamp_volume(float v) { return std::isfinite(v) ? std::clamp(v, 0.0f, 1.0f) : 0.0f; }

}  // namespace

StereoVolume spatial_volume(const AudioListener& listener, Vec3 source, const SoundRange& range) {
    const float nearest = std::max(range.min_distance, 0.01f);
    const float farthest = std::max(range.max_distance, nearest);
    const Vec3 way = source - listener.position;
    const float distance = length(way);
    if (!(distance < farthest)) return {0.0f, 0.0f};  // also when it is not a number
    float volume = 1.0f;
    if (distance > nearest) {
        // Half as loud at twice the distance, and smoothly to nothing at the end.
        const float part = (distance - nearest) / (farthest - nearest);
        volume = nearest / distance * (1.0f - part * part);
    }
    constexpr float kFarEar = 0.75f;  // so much of the sound can be missing there
    const float side = std::clamp(dot(way, listener.right) / std::max(distance, nearest), -1.0f, 1.0f) * kFarEar;
    return {volume * std::sqrt(1.0f - std::max(side, 0.0f)), volume * std::sqrt(1.0f + std::min(side, 0.0f))};
}

class Sound {
public:
    Sound(std::shared_ptr<Library> library, MIX_Audio* audio) : library_(std::move(library)), audio_(audio) {}
    ~Sound() { MIX_DestroyAudio(audio_); }
    Sound(const Sound&) = delete;
    Sound& operator=(const Sound&) = delete;
    MIX_Audio* audio() const { return audio_; }

    static constexpr int kLevels = 100;  // per second
    // How loud each hundredth of a second is, 255 for the loudest. Main thread; made when it is asked for.
    const std::vector<std::uint8_t>& levels() const {
        if (!measured_) {
            measured_ = true;
            measure();
        }
        return levels_;
    }

private:
    void measure() const;
    std::shared_ptr<Library> library_;
    MIX_Audio* audio_;
    mutable std::vector<std::uint8_t> levels_;
    mutable bool measured_ = false;
};

void Sound::measure() const {
    // Played into memory with the format of the file, so that nothing is converted.
    SDL_AudioSpec spec{};
    if (!MIX_GetAudioFormat(audio_, &spec) || spec.freq < kLevels * 2 || spec.channels < 1) return;
    spec.format = SDL_AUDIO_F32;
    MIX_Mixer* mixer = MIX_CreateMixer(&spec);
    MIX_Track* track = mixer ? MIX_CreateTrack(mixer) : nullptr;
    if (track && MIX_SetTrackAudio(track, audio_) && MIX_PlayTrack(track, 0)) {
        constexpr std::size_t kLongest = 600 * kLevels;  // ten minutes
        const std::size_t samples = static_cast<std::size_t>(spec.freq / kLevels) * static_cast<std::size_t>(spec.channels);
        std::vector<float> block(samples), loud;
        while (loud.size() < kLongest && MIX_TrackPlaying(track)) {
            if (MIX_Generate(mixer, block.data(), static_cast<int>(block.size() * sizeof(float))) <= 0) break;
            float sum = 0.0f;
            for (const float v : block)
                sum += v * v;
            loud.push_back(sum / static_cast<float>(samples));
        }
        float loudest = 0.0f;
        std::vector<float> even(loud.size());
        for (std::size_t i = 0; i < loud.size(); ++i) {  // over three hundredths, or low voices flicker
            const float before = i > 0 ? loud[i - 1] : 0.0f, after = i + 1 < loud.size() ? loud[i + 1] : 0.0f;
            even[i] = std::sqrt((before + loud[i] + after) / 3.0f);
            loudest = std::max(loudest, even[i]);
        }
        for (const float v : even)
            levels_.push_back(static_cast<std::uint8_t>(loudest > 1e-4f ? std::lround(v / loudest * 255.0f) : 0));
    }
    if (track) MIX_DestroyTrack(track);
    if (mixer) MIX_DestroyMixer(mixer);
}

struct AudioSystem::Impl {
    // One sound that plays, waits for its file, or has ended (then `track` is not playing).
    struct Playback {
        AssetHandle<Sound> handle;
        std::shared_ptr<const Sound> sound;     // the object that plays, also after a hot reload
        TrackPtr track;
        PlayOptions options;
        float fade_in = 0.0f;
        std::optional<StereoVolume> stereo;     // set for sounds with a position
        bool started = false;
        bool ended = false;
    };
    // For `level`: where a voice is by the time of the game. What is heard is no measure: it depends on the computer.
    struct Speech {
        VoiceId voice = 0;
        AssetHandle<Sound> handle;
        double since = 0.0;   // game time of the last change
        double place = 0.0;   // seconds in the sound at that time
        double speed = 1.0;
        bool loop = false;
        AudioBus bus = AudioBus::Sfx;
    };
    std::vector<Speech> speeches;
    double game_time = 0.0;
    static double speed_of(float pitch) { return std::isfinite(pitch) ? std::clamp(static_cast<double>(pitch), 0.01, 100.0) : 1.0; }
    double place_of(const Speech& s) const { return s.place + (game_time - s.since) * s.speed; }
    void forget_ended() {
        std::erase_if(speeches, [&](const Speech& s) {
            if (s.loop || !s.handle) return s.handle.state() == AssetState::Failed;
            const Sint64 frames = MIX_GetAudioDuration(s.handle->audio());
            return frames >= 0 && place_of(s) * 1000.0 > static_cast<double>(MIX_AudioFramesToMS(s.handle->audio(), frames));
        });
    }

    struct Source {
        VoiceId voice = 0;
        AudioSource settings;
    };

    std::shared_ptr<Library> library = std::make_shared<Library>();
    MIX_Mixer* mixer = nullptr;
    bool device = false;
    std::vector<float> silence;                 // output buffer when there is no device
    Uint64 last_time = 0;
    double owed_frames = 0.0;

    AudioConfig config;
    std::optional<AudioListener> listener;
    AssetManager* assets = nullptr;
    bool paused = false;

    std::vector<std::pair<VoiceId, Playback>> voices;     // oldest first
    VoiceId next_voice = 1;
    std::unordered_map<Entity, Source> sources;

    Playback current_music;
    AssetId music_id;
    std::vector<Playback> old_music;            // fades out

    static constexpr int kRate = 44100;
    static constexpr int kChannels = 2;

    ~Impl() {
        voices.clear();
        old_music.clear();
        current_music = {};
        if (mixer) MIX_DestroyMixer(mixer);
    }

    float bus_volume(AudioBus bus) const { return bus == AudioBus::Music ? config.music_volume : config.sfx_volume; }
    void apply_volume(const Playback& p) const {
        if (p.track) MIX_SetTrackGain(p.track.get(), clamp_volume(p.options.volume) * bus_volume(p.options.bus));
    }

    void apply_position(Playback& p) const {
        if (!p.track || (!p.options.position && !p.stereo)) return;
        StereoVolume volume;
        if (p.options.position && listener) volume = spatial_volume(*listener, *p.options.position, p.options.range);
        const MIX_StereoGains gains{volume.left, volume.right};
        if (MIX_SetTrackStereo(p.track.get(), &gains)) p.stereo = volume;
    }

    Playback make(AssetId id, const PlayOptions& options, float fade_in) {
        Playback p;
        p.options = options;
        p.fade_in = fade_in;
        if (!assets || !mixer || id.empty()) {
            p.ended = true;
            return p;
        }
        p.handle = assets->load<Sound>(id);
        try_start(p);
        return p;
    }

    // SDL_mixer 3.2.6 writes past its buffer when a mono sound is first asked for a single frame. This keeps it at two
    // or more as long as the output is made in blocks of at least 128 frames.
    float lowest_pitch(MIX_Audio* audio) const {
        SDL_AudioSpec in{}, out{};
        if (!MIX_GetAudioFormat(audio, &in) || !MIX_GetMixerFormat(mixer, &out) || in.freq <= 0) return 0.1f;
        return std::min(1.0f, static_cast<float>(out.freq) / (64.0f * static_cast<float>(in.freq)));
    }

    float safe_pitch(const Playback& p) const {
        const float pitch = p.options.pitch;
        return std::isfinite(pitch) ? std::clamp(pitch, lowest_pitch(p.sound->audio()), 100.0f) : 1.0f;
    }

    void try_start(Playback& p) {
        if (p.started || p.ended) return;
        if (p.handle.state() == AssetState::Failed) {
            p.ended = true;  // the asset manager has logged why
            return;
        }
        if (!p.handle) return;
        run_silently();  // the time until now is not part of this sound
        p.sound = p.handle.share();
        p.track.reset(MIX_CreateTrack(mixer));
        const SDL_PropertiesID play = SDL_CreateProperties();
        SDL_SetNumberProperty(play, MIX_PROP_PLAY_LOOPS_NUMBER, p.options.loop ? -1 : 0);
        if (p.fade_in > 0.0f) {
            SDL_SetNumberProperty(play, MIX_PROP_PLAY_FADE_IN_MILLISECONDS_NUMBER, std::lround(p.fade_in * 1000.0f));
        }
        apply_volume(p);
        apply_position(p);
        p.started = p.track && MIX_SetTrackAudio(p.track.get(), p.sound->audio()) &&
                    MIX_SetTrackFrequencyRatio(p.track.get(), safe_pitch(p)) && MIX_PlayTrack(p.track.get(), play);
        SDL_DestroyProperties(play);
        if (!p.started) {
            log::warn("audio: cannot play '{}': {}", p.handle.id().str(), SDL_GetError());
            p.ended = true;
        } else if (paused) {
            MIX_PauseTrack(p.track.get());
        }
    }

    static bool alive(const Playback& p) {
        if (p.ended) return false;
        return !p.started || MIX_TrackPlaying(p.track.get()) || MIX_TrackPaused(p.track.get());
    }

    Playback* find(VoiceId id) {
        const auto it = std::find_if(voices.begin(), voices.end(), [&](const auto& v) { return v.first == id; });
        return it == voices.end() ? nullptr : &it->second;
    }

    void remove_ended() {
        std::erase_if(voices, [](const auto& v) { return !alive(v.second); });
        std::erase_if(old_music, [](const Playback& p) { return !alive(p); });
    }

    void end_music(float fade_seconds) {
        if (fade_seconds > 0.0f && current_music.started && alive(current_music)) {
            MIX_Track* track = current_music.track.get();
            MIX_StopTrack(track, std::max<Sint64>(1, MIX_TrackMSToFrames(track, std::lround(fade_seconds * 1000.0f))));
            old_music.push_back(std::move(current_music));
        }
        current_music = {};
        music_id = {};
    }

    // Without a device nobody asks the mixer for data. Do it here at the speed of real time, so that sounds end.
    void run_silently() {
        if (device || !mixer) return;
        const Uint64 now = SDL_GetTicksNS();
        const double seconds = std::min(static_cast<double>(now - last_time) * 1e-9, 1.0);
        last_time = now;
        if (paused) return;
        owed_frames += seconds * kRate;
        // Whole blocks only, see lowest_pitch.
        constexpr std::size_t kBlock = 512;
        const std::size_t frames = static_cast<std::size_t>(owed_frames) / kBlock * kBlock;
        if (frames == 0) return;
        owed_frames -= static_cast<double>(frames);
        silence.resize(frames * kChannels);
        MIX_Generate(mixer, silence.data(), static_cast<int>(silence.size() * sizeof(float)));
    }
};

AudioSystem::AudioSystem() : impl_(std::make_unique<Impl>()) {}
AudioSystem::~AudioSystem() = default;

std::unique_ptr<AudioSystem> AudioSystem::create(const AudioConfig& config) {
    std::unique_ptr<AudioSystem> audio(new AudioSystem());
    Impl& a = *audio->impl_;
    a.config.master_volume = clamp_volume(config.master_volume);
    a.config.sfx_volume = clamp_volume(config.sfx_volume);
    a.config.music_volume = clamp_volume(config.music_volume);
    a.config.max_voices = std::max(config.max_voices, 1);
    if (!a.library->started) {
        log::warn("audio: cannot start SDL_mixer, there will be no sound: {}", SDL_GetError());
        return audio;
    }
    a.mixer = MIX_CreateMixerDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr);
    a.device = a.mixer != nullptr;
    if (!a.device) {
        log::warn("audio: no device, there will be no sound: {}", SDL_GetError());
        const SDL_AudioSpec spec{SDL_AUDIO_F32, Impl::kChannels, Impl::kRate};
        a.mixer = MIX_CreateMixer(&spec);
        a.last_time = SDL_GetTicksNS();
    }
    if (a.mixer) MIX_SetMixerGain(a.mixer, a.config.master_volume);
    return audio;
}

void AudioSystem::register_assets(AssetManager& assets) {
    impl_->assets = &assets;
    assets.register_type<Sound>(
        "sound", [library = impl_->library](const AssetSource& source) -> Result<AssetFinish<Sound>> {
            free_sdl_data_at_thread_end();
            bool stream = false;
            if (source.info.options.is_object()) {
                for (const auto& [key, value] : source.info.options.items()) {
                    if (key != "stream") return Error{"unknown sound option '" + key + "'"};
                    if (!value.is_boolean()) return Error{"sound option \"stream\" must be true or false"};
                    stream = value.get<bool>();
                }
            }
            if (!library->started) return Error{"SDL_mixer is not running"};
            if (source.data.empty()) return Error{"the sound file is empty"};
            SDL_IOStream* io = SDL_IOFromConstMem(source.data.data(), source.data.size());
            MIX_Audio* audio = io ? MIX_LoadAudio_IO(nullptr, io, !stream, true) : nullptr;
            if (!audio) return Error{std::string("cannot read the sound: ") + SDL_GetError()};
            auto sound = std::make_shared<const Sound>(library, audio);
            return AssetFinish<Sound>([sound]() -> Result<std::shared_ptr<const Sound>> { return sound; });
        });
}

VoiceId AudioSystem::play(AssetId sound, const PlayOptions& options) {
    Impl& a = *impl_;
    a.remove_ended();
    a.forget_ended();
    Impl::Playback playback = a.make(sound, options, 0.0f);
    if (playback.ended) return 0;
    if (a.voices.size() >= static_cast<std::size_t>(a.config.max_voices)) {
        const auto oldest = std::find_if(a.voices.begin(), a.voices.end(), [](const auto& v) {
            return v.second.options.bus == AudioBus::Sfx && !v.second.options.loop;
        });
        if (oldest == a.voices.end()) return 0;
        a.voices.erase(oldest);
    }
    const VoiceId id = a.next_voice++;
    a.speeches.push_back({id, playback.handle, a.game_time, 0.0, Impl::speed_of(options.pitch), options.loop,
                           options.bus});
    a.voices.emplace_back(id, std::move(playback));
    return id;
}

void AudioSystem::stop(VoiceId voice) {
    std::erase_if(impl_->voices, [&](const auto& v) { return v.first == voice; });
    std::erase_if(impl_->speeches, [&](const Impl::Speech& s) { return s.voice == voice; });
}

void AudioSystem::set_volume(VoiceId voice, float volume) {
    if (Impl::Playback* p = impl_->find(voice)) {
        p->options.volume = clamp_volume(volume);
        impl_->apply_volume(*p);
    }
}

void AudioSystem::set_pitch(VoiceId voice, float pitch) {
    for (Impl::Speech& s : impl_->speeches) {
        if (s.voice != voice) continue;
        s.place = impl_->place_of(s);
        s.since = impl_->game_time;
        s.speed = Impl::speed_of(pitch);
    }
    if (Impl::Playback* p = impl_->find(voice)) {
        impl_->run_silently();  // the time until now had the old pitch
        p->options.pitch = pitch;
        if (p->started) MIX_SetTrackFrequencyRatio(p->track.get(), impl_->safe_pitch(*p));
    }
}

void AudioSystem::set_position(VoiceId voice, Vec3 position) {
    if (Impl::Playback* p = impl_->find(voice)) {
        p->options.position = position;
        impl_->apply_position(*p);
    }
}

StereoVolume AudioSystem::stereo_volume(VoiceId voice) const {
    const Impl::Playback* p = impl_->find(voice);
    return p && p->stereo ? *p->stereo : StereoVolume{};
}

void AudioSystem::set_listener(const std::optional<AudioListener>& listener) { impl_->listener = listener; }

bool AudioSystem::playing(VoiceId voice) const {
    const Impl::Playback* p = impl_->find(voice);
    return p && Impl::alive(*p);
}

std::optional<float> AudioSystem::level(VoiceId voice, float ahead) const {
    const auto it = std::find_if(impl_->speeches.begin(), impl_->speeches.end(),
                                 [&](const Impl::Speech& s) { return s.voice == voice; });
    if (it == impl_->speeches.end() || it->handle.state() == AssetState::Failed) return std::nullopt;
    if (!it->handle) return 0.0f;  // still loading
    const std::vector<std::uint8_t>& levels = it->handle->levels();
    if (levels.empty()) return std::nullopt;
    const double length = static_cast<double>(levels.size());
    double at = impl_->place_of(*it) * Sound::kLevels;
    if (!it->loop && at >= length) return std::nullopt;
    at += static_cast<double>(ahead) * it->speed * Sound::kLevels;
    if (it->loop) at = std::fmod(at, length);
    if (!(at >= 0.0) || at >= length) return 0.0f;
    const auto i = static_cast<std::size_t>(at);
    const float next = i + 1 < levels.size() ? levels[i + 1] : it->loop ? levels.front() : 0.0f;
    return lerp(levels[i], next, static_cast<float>(at - static_cast<double>(i))) / 255.0f;
}

void AudioSystem::advance(double seconds) { impl_->game_time += seconds; }

void AudioSystem::stop_effects() {
    std::erase_if(impl_->speeches, [](const Impl::Speech& s) { return s.bus == AudioBus::Sfx; });
    std::erase_if(impl_->voices, [](const auto& v) { return v.second.options.bus == AudioBus::Sfx; });
}

void AudioSystem::play_music(AssetId sound, float volume, float fade_seconds, bool loop) {
    if (sound.empty()) return stop_music(fade_seconds);
    if (music() == sound) return;
    impl_->end_music(fade_seconds);
    PlayOptions options;
    options.volume = volume;
    options.loop = loop;
    options.bus = AudioBus::Music;
    impl_->current_music = impl_->make(sound, options, fade_seconds);
    impl_->music_id = sound;
}

void AudioSystem::stop_music(float fade_seconds) { impl_->end_music(fade_seconds); }

AssetId AudioSystem::music() const { return Impl::alive(impl_->current_music) ? impl_->music_id : AssetId{}; }

void AudioSystem::set_master_volume(float volume) {
    impl_->config.master_volume = clamp_volume(volume);
    if (impl_->mixer) MIX_SetMixerGain(impl_->mixer, impl_->config.master_volume);
}

void AudioSystem::set_bus_volume(AudioBus bus, float volume) {
    (bus == AudioBus::Music ? impl_->config.music_volume : impl_->config.sfx_volume) = clamp_volume(volume);
    for (const auto& [id, p] : impl_->voices)
        impl_->apply_volume(p);
    for (const Impl::Playback& p : impl_->old_music)
        impl_->apply_volume(p);
    impl_->apply_volume(impl_->current_music);
}

float AudioSystem::master_volume() const { return impl_->config.master_volume; }
float AudioSystem::bus_volume(AudioBus bus) const { return impl_->bus_volume(bus); }

void AudioSystem::set_paused(bool paused) {
    if (impl_->paused == paused || !impl_->mixer) return;
    impl_->run_silently();
    impl_->paused = paused;
    if (paused)
        MIX_PauseAllTracks(impl_->mixer);
    else
        MIX_ResumeAllTracks(impl_->mixer);
}

void AudioSystem::update(Registry& registry) {
    MAZE_PROFILE_SCOPE("audio");
    Impl& a = *impl_;
    if (!a.mixer) return;
    a.run_silently();

    for (auto& [id, p] : a.voices)
        a.try_start(p);
    a.try_start(a.current_music);
    a.remove_ended();

    // Sources whose entity or component is gone, or that got another sound.
    std::erase_if(a.sources, [&](const auto& entry) {
        const AudioSource* now = registry.try_get<AudioSource>(entry.first);
        const bool keep = now && now->sound == entry.second.settings.sound && now->loop == entry.second.settings.loop;
        if (!keep) stop(entry.second.voice);
        return !keep;
    });
    for (const Entity e : registry.view<AudioSource>().entities()) {
        const AudioSource& now = registry.get<AudioSource>(e);
        const auto it = a.sources.find(e);
        if (it == a.sources.end()) {
            if (!now.play_on_start || now.sound.empty()) continue;
            PlayOptions options;
            options.volume = now.volume;
            options.loop = now.loop;
            options.bus = now.bus;
            if (const SpatialSound* spatial = registry.try_get<SpatialSound>(e)) {
                options.position = world_pose(registry, e).position;
                options.range = {spatial->min_distance, spatial->max_distance};
            }
            a.sources[e] = {play(now.sound, options), now};
        } else if (!(now == it->second.settings)) {
            it->second.settings = now;
            if (Impl::Playback* p = a.find(it->second.voice)) {
                p->options.volume = clamp_volume(now.volume);
                p->options.bus = now.bus;
                a.apply_volume(*p);
            }
        }
    }
    for (const auto& [e, source] : a.sources) {
        const SpatialSound* spatial = registry.try_get<SpatialSound>(e);
        Impl::Playback* p = a.find(source.voice);
        if (!p || (!spatial && !p->options.position)) continue;
        p->options.position = spatial ? std::optional(world_pose(registry, e).position) : std::nullopt;
        if (spatial) p->options.range = {spatial->min_distance, spatial->max_distance};
    }
    for (auto& [id, p] : a.voices)
        a.apply_position(p);
}

}  // namespace maze

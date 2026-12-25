#include "maze/audio/audio.hpp"
#include "maze/ecs/component_registry.hpp"

namespace maze {

void register_audio_components(ComponentRegistry& components) {
    components.add<AudioSource>("AudioSource")
        .field("sound", &AudioSource::sound, {.asset_type = "sound"})
        .field("volume", &AudioSource::volume, {.min = 0.0, .max = 1.0})
        .field("loop", &AudioSource::loop)
        .field("play_on_start", &AudioSource::play_on_start)
        .enum_field("bus", &AudioSource::bus, {{"sfx", AudioBus::Sfx}, {"music", AudioBus::Music}},
                    {.help = "Which volume setting applies."});
}

}  // namespace maze

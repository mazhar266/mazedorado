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
    components.add<SpatialSound>("SpatialSound")
        .field("min_distance", &SpatialSound::min_distance,
               {.help = "Full volume up to this distance, in metres.", .min = 0.01})
        .field("max_distance", &SpatialSound::max_distance, {.help = "Silent from this distance on.", .min = 0.01})
        .only_in(Dimension::Three)
        .since(2);
}

}  // namespace maze

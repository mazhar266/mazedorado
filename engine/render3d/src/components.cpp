#include "maze/render3d/components.hpp"

#include "maze/ecs/component_registry.hpp"

namespace maze {

void register_render3d_components(ComponentRegistry& components) {
    components.add<Camera3D>("Camera3D")
        .field("active", &Camera3D::active, {.help = "The first active camera is used."})
        .enum_field("projection", &Camera3D::projection,
                    {{"perspective", Projection::Perspective}, {"orthographic", Projection::Orthographic}})
        .field("fov", &Camera3D::fov, {.help = "Perspective: vertical angle in degrees.", .min = 1, .max = 170})
        .field("height", &Camera3D::height, {.help = "Orthographic: visible height in metres.", .min = 0.001})
        .field("near", &Camera3D::near_plane, {.help = "Nothing closer is drawn. Metres.", .min = 0.001})
        .field("far", &Camera3D::far_plane, {.help = "Orthographic: nothing further is drawn. Metres.", .min = 0.002})
        .field("focus_distance", &Camera3D::focus_distance,
               {.help = "Sharp at this distance, blurred before and behind. Metres; 0: all is sharp.",
                .min = 0,
                .since = 2})
        .field("f_stop", &Camera3D::f_stop, {.help = "Smaller blurs more.", .min = 0.05, .max = 64, .since = 2})
        .field("motion_blur", &Camera3D::motion_blur,
               {.help = "How long the shutter is open; 0.5 looks like film.", .min = 0, .max = 1, .since = 2})
        .only_in(Dimension::Three)
        .since(2);
    components.add<MeshRenderer>("MeshRenderer")
        .enum_field("shape", &MeshRenderer::shape,
                    {{"model", MeshShape::Model},
                     {"box", MeshShape::Box},
                     {"sphere", MeshShape::Sphere},
                     {"plane", MeshShape::Plane},
                     {"cylinder", MeshShape::Cylinder},
                     {"capsule", MeshShape::Capsule}},
                    {.help = "A simple shape, or the model below."})
        .field("model", &MeshRenderer::model, {.asset_type = "model"})
        .field("node", &MeshRenderer::node, {.help = "Only this part of the model; empty: all of it."})
        .field("materials", &MeshRenderer::materials,
               {.asset_type = "material", .help = "Replace the model's materials, in the order of the file."})
        .field("color", &MeshRenderer::color, {.help = "Multiplied with the base colour."})
        .field("visible", &MeshRenderer::visible)
        .field("cast_shadows", &MeshRenderer::cast_shadows)
        .field("receive_shadows", &MeshRenderer::receive_shadows)
        .field("draw_distance", &MeshRenderer::draw_distance,
               {.help = "Not drawn further away. Metres; 0: no limit.", .min = 0})
        .field("offset", &MeshRenderer::offset,
               {.help = "Moves the shape or model relative to the entity.", .since = 2})
        .field("lod_models", &MeshRenderer::lod_models,
               {.asset_type = "model", .help = "Simpler models for the distance, up to three.", .since = 2})
        .field("lod_distances", &MeshRenderer::lod_distances,
               {.help = "Metres from which each of lod_models is drawn; rising.", .since = 2})
        .field("fade_distance", &MeshRenderer::fade_distance,
               {.help = "Dissolves over so many metres before draw_distance.", .min = 0, .since = 2})
        .field("wetness", &MeshRenderer::wetness,
               {.help = "At least so wet, whatever the weather.", .min = 0, .max = 1, .since = 2})
        .only_in(Dimension::Three)
        .since(2);
    components.add<DirectionalLight>("DirectionalLight")
        .field("color", &DirectionalLight::color)
        .field("intensity", &DirectionalLight::intensity, {.help = "Lux.", .min = 0})
        .field("cast_shadows", &DirectionalLight::cast_shadows)
        .only_in(Dimension::Three)
        .since(2);
    components.add<PointLight>("PointLight")
        .field("color", &PointLight::color)
        .field("intensity", &PointLight::intensity, {.help = "Candela.", .min = 0})
        .field("range", &PointLight::range, {.help = "No light beyond. Metres.", .min = 0.001})
        .field("cast_shadows", &PointLight::cast_shadows)
        .only_in(Dimension::Three)
        .since(2);
    components.add<SpotLight>("SpotLight")
        .field("color", &SpotLight::color)
        .field("intensity", &SpotLight::intensity, {.help = "Candela.", .min = 0})
        .field("range", &SpotLight::range, {.help = "No light beyond. Metres.", .min = 0.001})
        .field("inner_angle", &SpotLight::inner_angle,
               {.help = "Full light inside. From the middle.", .min = 0, .max = 89})
        .field("outer_angle", &SpotLight::outer_angle,
               {.help = "No light outside. From the middle.", .min = 0.1, .max = 89})
        .field("cast_shadows", &SpotLight::cast_shadows)
        .only_in(Dimension::Three)
        .since(2);
    components.add<Environment>("Environment")
        .enum_field("sky", &Environment::sky,
                    {{"color", SkyKind::Color}, {"gradient", SkyKind::Gradient}, {"texture", SkyKind::Texture}})
        .field("sky_color", &Environment::sky_color)
        .field("horizon_color", &Environment::horizon_color, {.help = "For a gradient."})
        .field("ground_color", &Environment::ground_color, {.help = "For a gradient."})
        .field("sky_texture", &Environment::sky_texture, {.asset_type = "image", .help = "A 360 degree picture."})
        .field("sky_rotation", &Environment::sky_rotation, {.help = "Turns the texture. Degrees."})
        .field("sky_intensity", &Environment::sky_intensity, {.min = 0})
        .field("clouds", &Environment::clouds, {.help = "0: none, 1: the whole sky.", .min = 0, .max = 1, .since = 2})
        .field("cloud_color", &Environment::cloud_color, {.help = "In the light.", .since = 2})
        .field("cloud_darkness", &Environment::cloud_darkness,
               {.help = "How dark thick ones are.", .min = 0, .max = 1, .since = 2})
        .field("cloud_size", &Environment::cloud_size, {.help = "Metres.", .min = 10, .since = 2})
        .field("cloud_speed", &Environment::cloud_speed, {.help = "Metres per second, with the wind.", .since = 2})
        .field("ambient_color", &Environment::ambient_color, {.help = "Multiplied with the light from the sky."})
        .field("ambient_intensity", &Environment::ambient_intensity, {.min = 0})
        .field("fog_color", &Environment::fog_color)
        .field("fog_density", &Environment::fog_density, {.help = "Per metre; 0: no fog.", .min = 0})
        .field("fog_start", &Environment::fog_start, {.help = "No fog up to this distance. Metres.", .min = 0})
        .field("fog_height", &Environment::fog_height, {.help = "Dense up to this height.", .since = 2})
        .field("fog_fade_height", &Environment::fog_fade_height,
               {.help = "Metres in which it thins out above; 0: the same at every height.", .min = 0, .since = 2})
        .field("fog_light", &Environment::fog_light,
               {.help = "Sun and lamps seen in the fog; 1 is natural.", .min = 0, .max = 20, .since = 2})
        .field("fog_forward", &Environment::fog_forward,
               {.help = "0: throws light to all sides; near 1: shines before the sun.",
                .min = 0,
                .max = 0.95,
                .since = 2})
        .field("fog_noise", &Environment::fog_noise,
               {.help = "Clouds in the fog. Needs volumetric_fog.", .min = 0, .max = 1, .since = 2})
        .field("fog_noise_size", &Environment::fog_noise_size, {.help = "Metres.", .min = 0.1, .since = 2})
        .field("reflections", &Environment::reflections,
               {.help = "Smooth surfaces mirror the picture.", .min = 0, .max = 1, .since = 2})
        .field("contact_shadows", &Environment::contact_shadows,
               {.help = "Length of fine shadows of the sun. Metres; 0: none.", .min = 0, .max = 2, .since = 2})
        .field("bounce_light", &Environment::bounce_light,
               {.help = "Surfaces throw light on each other; 1 is natural.", .min = 0, .max = 4, .since = 2})
        .field("exposure", &Environment::exposure, {.help = "+1 is twice as bright.", .min = -24, .max = 24})
        .field("auto_exposure", &Environment::auto_exposure,
               {.help = "Follows the brightness of the picture.", .since = 2})
        .field("auto_exposure_min", &Environment::auto_exposure_min, {.min = -24, .max = 24, .since = 2})
        .field("auto_exposure_max", &Environment::auto_exposure_max, {.min = -24, .max = 24, .since = 2})
        .field("auto_exposure_speed", &Environment::auto_exposure_speed,
               {.help = "Per second.", .min = 0.01, .max = 100, .since = 2})
        .enum_field("tone_mapping", &Environment::tone_mapping,
                    {{"none", ToneMapping::None}, {"aces", ToneMapping::Aces}, {"agx", ToneMapping::Agx}})
        .field("temperature", &Environment::temperature,
               {.help = "-1 cold to 1 warm.", .min = -1, .max = 1, .since = 2})
        .field("tint", &Environment::tint, {.help = "-1 green to 1 magenta.", .min = -1, .max = 1, .since = 2})
        .field("contrast", &Environment::contrast, {.min = 0, .max = 2, .since = 2})
        .field("saturation", &Environment::saturation, {.help = "0: gray.", .min = 0, .max = 2, .since = 2})
        .field("lift", &Environment::lift, {.help = "Added to dark parts: red, green, blue.", .since = 2})
        .field("gamma", &Environment::gamma, {.help = "Above 1 brightens the middle.", .since = 2})
        .field("gain", &Environment::gain, {.help = "Multiplies bright parts.", .since = 2})
        .field("vignette", &Environment::vignette, {.help = "Darker corners.", .min = 0, .max = 1, .since = 2})
        .field("grain", &Environment::grain, {.help = "Grain of film.", .min = 0, .max = 1, .since = 2})
        .only_in(Dimension::Three)
        .since(2);
    components.add<FogVolume>("FogVolume")
        .field("active", &FogVolume::active)
        .field("size", &FogVolume::size, {.help = "Of the box, in metres."})
        .field("density", &FogVolume::density, {.help = "Added to the fog of the Environment.", .min = 0})
        .field("color", &FogVolume::color, {.help = "In the light of the sky."})
        .field("softness", &FogVolume::softness, {.help = "Fades out at its sides. Metres.", .min = 0})
        .only_in(Dimension::Three)
        .since(2);
    components.add<ParticleEmitter3D>("ParticleEmitter3D")
        .field("active", &ParticleEmitter3D::active, {.help = "Off: no new particles."})
        .field("rate", &ParticleEmitter3D::rate, {.help = "New particles per second.", .min = 0, .max = 20000})
        .field("burst", &ParticleEmitter3D::burst,
               {.help = "So many at once, at the start and when trigger changes.", .min = 0, .max = 20000})
        .field("trigger", &ParticleEmitter3D::trigger, {.help = "Change it to emit a burst."})
        .field("max_particles", &ParticleEmitter3D::max_particles, {.min = 1, .max = 20000})
        .field("seed", &ParticleEmitter3D::seed, {.help = "0: another one for each entity."})
        .field("local_space", &ParticleEmitter3D::local_space, {.help = "Move along with the entity."})
        .field("box", &ParticleEmitter3D::box, {.help = "Particles appear in a box of this size. Metres."})
        .field("direction", &ParticleEmitter3D::direction)
        .field("spread", &ParticleEmitter3D::spread,
               {.help = "Largest angle away from the direction. Degrees.", .min = 0, .max = 180})
        .field("speed", &ParticleEmitter3D::speed, {.help = "Metres per second."})
        .field("speed_random", &ParticleEmitter3D::speed_random, {.min = 0, .max = 1})
        .field("lifetime", &ParticleEmitter3D::lifetime, {.help = "Seconds.", .min = 0.01, .max = 120})
        .field("lifetime_random", &ParticleEmitter3D::lifetime_random, {.min = 0, .max = 1})
        .field("size_random", &ParticleEmitter3D::size_random, {.min = 0, .max = 1})
        .field("gravity", &ParticleEmitter3D::gravity, {.help = "Downwards; negative rises."})
        .field("drag", &ParticleEmitter3D::drag, {.help = "How fast it takes the speed of the wind.", .min = 0})
        .field("wind", &ParticleEmitter3D::wind, {.help = "Metres per second. Needs drag."})
        .field("size_start", &ParticleEmitter3D::size_start, {.help = "Metres.", .min = 0})
        .field("size_end", &ParticleEmitter3D::size_end, {.help = "Metres.", .min = 0})
        .field("color_start", &ParticleEmitter3D::color_start)
        .field("color_end", &ParticleEmitter3D::color_end)
        .field("fade_in", &ParticleEmitter3D::fade_in,
               {.help = "Part of the life until the full colour.", .min = 0, .max = 1})
        .field("intensity", &ParticleEmitter3D::intensity, {.help = "Brightness.", .min = 0})
        .field("spin", &ParticleEmitter3D::spin, {.help = "Degrees per second."})
        .field("stretch", &ParticleEmitter3D::stretch, {.help = "Seconds; for sparks and rain.", .min = 0})
        .field("texture", &ParticleEmitter3D::texture, {.asset_type = "image", .help = "Empty: a soft dot."})
        .enum_field("blend", &ParticleEmitter3D::blend,
                    {{"alpha", ParticleBlend::Alpha}, {"additive", ParticleBlend::Additive}})
        .field("lit", &ParticleEmitter3D::lit, {.help = "By the sky and the sun."})
        .field("softness", &ParticleEmitter3D::softness, {.help = "Fades out in front of things. Metres.", .min = 0})
        .only_in(Dimension::Three)
        .since(2);
    components.add<Weather>("Weather")
        .field("rain", &Weather::rain, {.help = "Rings on water and in puddles.", .min = 0, .max = 1})
        .field("wetness", &Weather::wetness, {.help = "Of everything without a roof above it.", .min = 0, .max = 1})
        .field("puddles", &Weather::puddles, {.help = "On materials that can hold them.", .min = 0, .max = 1})
        .field("wind_direction", &Weather::wind_direction, {.help = "Where it blows to. Degrees about y; 0: -z."})
        .field("wind_speed", &Weather::wind_speed, {.help = "Metres per second.", .min = 0, .max = 100})
        .field("wind_gusts", &Weather::wind_gusts, {.help = "How uneven it is.", .min = 0, .max = 1})
        .field("gust_size", &Weather::gust_size, {.help = "Metres from one gust to the next.", .min = 0.1})
        .only_in(Dimension::Three)
        .since(2);
    components.add<PlantBender>("PlantBender")
        .field("radius", &PlantBender::radius, {.help = "Metres.", .min = 0, .max = 100})
        .field("strength", &PlantBender::strength, {.min = 0, .max = 4})
        .only_in(Dimension::Three)
        .since(2);
    components.add<Decal>("Decal")
        .field("material", &Decal::material, {.asset_type = "material"})
        .field("size", &Decal::size, {.help = "Of the box; y is the depth. Metres."})
        .field("color", &Decal::color, {.help = "Multiplied with the base colour."})
        .field("order", &Decal::order, {.help = "Higher ones lie on top."})
        .field("max_angle", &Decal::max_angle,
               {.help = "Nothing on surfaces that are steeper. Degrees.", .min = 1, .max = 90})
        .field("draw_distance", &Decal::draw_distance, {.help = "Metres; 0: no limit.", .min = 0})
        .field("visible", &Decal::visible)
        .only_in(Dimension::Three)
        .since(2);
    components.add<Water>("Water")
        .field("size", &Water::size, {.help = "Along x and z. Metres."})
        .field("color", &Water::color, {.help = "Of deep water."})
        .field("clearness", &Water::clearness, {.help = "Metres that one sees into it.", .min = 0.01})
        .field("roughness", &Water::roughness, {.min = 0, .max = 1})
        .field("wave_height", &Water::wave_height,
               {.help = "Metres between the lowest and the highest place.", .min = 0, .max = 20})
        .field("wave_length", &Water::wave_length, {.help = "Of the longest waves. Metres.", .min = 0.1})
        .field("wave_direction", &Water::wave_direction, {.help = "Where they run to. Degrees about y; 0: -z."})
        .field("wave_speed", &Water::wave_speed, {.help = "1 is natural.", .min = 0, .max = 10})
        .field("ripples", &Water::ripples, {.help = "Strength of the small ones.", .min = 0, .max = 1})
        .field("flow", &Water::flow, {.help = "Of a river, along x and z of the world. Metres per second."})
        .field("foam", &Water::foam, {.help = "At the shore and on high waves.", .min = 0, .max = 1})
        .field("shore", &Water::shore, {.help = "Depth over which the edge fades in. Metres.", .min = 0})
        .field("refraction", &Water::refraction, {.help = "Moves what is below.", .min = 0, .max = 1})
        .only_in(Dimension::Three)
        .since(2);
    components.add<WaterDisturber>("WaterDisturber")
        .field("radius", &WaterDisturber::radius, {.help = "Metres.", .min = 0, .max = 100})
        .field("strength", &WaterDisturber::strength, {.min = 0, .max = 4})
        .only_in(Dimension::Three)
        .since(2);
}

}  // namespace maze

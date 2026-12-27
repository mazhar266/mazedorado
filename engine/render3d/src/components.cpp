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
        .field("ambient_color", &Environment::ambient_color, {.help = "Multiplied with the light from the sky."})
        .field("ambient_intensity", &Environment::ambient_intensity, {.min = 0})
        .field("fog_color", &Environment::fog_color)
        .field("fog_density", &Environment::fog_density, {.help = "Per metre; 0: no fog.", .min = 0})
        .field("fog_start", &Environment::fog_start, {.help = "No fog up to this distance. Metres.", .min = 0})
        .field("exposure", &Environment::exposure, {.help = "+1 is twice as bright.", .min = -24, .max = 24})
        .enum_field("tone_mapping", &Environment::tone_mapping,
                    {{"none", ToneMapping::None}, {"aces", ToneMapping::Aces}, {"agx", ToneMapping::Agx}})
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
}

}  // namespace maze

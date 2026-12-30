#pragma once
// Components of the 3D renderer. JSON names, units and ranges are listed in docs/components.md.
// Lengths are metres, angles degrees. "Forward" is the entity's -z axis in the world.
//
// Light: colours are sRGB, as in 2D, and are multiplied with the intensity in linear space. Directional light is in lux,
// point and spot light in candela, as in glTF; the light of 1 candela at a distance of 1 metre is 1 lux. A white surface
// that faces a light of pi lux becomes white (1.0) at an exposure of 0. So small numbers near 1 work without thinking
// about units, and real values work with a negative exposure.
#include <string>
#include <vector>

#include "maze/core/asset_id.hpp"
#include "maze/core/math.hpp"
#include "maze/model/shapes.hpp"

namespace maze {

enum class Projection { Perspective, Orthographic };

// Looks along the entity's forward direction. The active camera with the lowest entity index is used.
struct Camera3D {
    bool active = true;
    Projection projection = Projection::Perspective;
    float fov = 60.0f;  // perspective: full vertical angle
    float height = 10.0f;  // orthographic: height of what is visible
    float near_plane = 0.1f;  // nothing closer is drawn
    float far_plane = 1000.0f;  // orthographic only; a perspective camera has no far plane

    // The lens. Things nearer or further than `focus_distance` get blurred, as by a lens in front of film of 24 mm
    // height; its focal length follows from `fov`.
    float focus_distance = 0.0f;  // metres; 0: everything is sharp
    float f_stop = 2.8f;  // smaller blurs more. Below 1 no real lens goes, but wide angles need it to show anything
    float motion_blur = 0.0f;  // how long the shutter is open, as part of a picture: 0.5 looks like film; 0: none
    bool operator==(const Camera3D&) const = default;
};

struct MeshRenderer {
    MeshShape shape = MeshShape::Model;
    AssetId model;  // manifest type "model"
    std::string node;  // only this node of the model and what is below it; empty: the whole model
    // Instead of the model's own materials, by their order in the file. An empty ID keeps the model's material. For the
    // other shapes the first one counts.
    std::vector<AssetId> materials;
    Color color;  // multiplied with the base colour of all materials
    bool visible = true;
    bool cast_shadows = true;
    bool receive_shadows = true;
    float draw_distance = 0.0f;  // metres; further away it is not drawn and casts no shadow; 0: no limit
    Vec3 offset;  // moves the picture relative to the entity, along its axes and with its scale, as in Collider3D
    // Other models for the distance, simpler ones first drawn from lod_distances.x on, then .y and .z; 0: not used.
    std::vector<AssetId> lod_models = {};
    Vec3 lod_distances = {};  // metres from the camera
    float fade_distance = 0.0f;  // metres in front of draw_distance over which it dissolves
    float wetness = 0.0f;  // 0 to 1: at least so wet, whatever the weather
    bool operator==(const MeshRenderer&) const = default;
};

// Light from very far away, such as the sun. Shines along the forward direction; the position does not matter.
struct DirectionalLight {
    Color color;
    float intensity = 3.0f;  // lux
    bool cast_shadows = true;
    bool operator==(const DirectionalLight&) const = default;
};

struct PointLight {
    Color color;
    float intensity = 10.0f;  // candela
    float range = 10.0f;  // no light beyond; fades out towards it
    bool cast_shadows = false;
    bool operator==(const PointLight&) const = default;
};

// Shines in a cone along the forward direction. Both angles are measured from its middle axis.
struct SpotLight {
    Color color;
    float intensity = 20.0f;  // candela
    float range = 10.0f;
    float inner_angle = 20.0f;  // full light inside; counts as outer_angle when it is larger
    float outer_angle = 30.0f;  // no light outside
    bool cast_shadows = false;
    bool operator==(const SpotLight&) const = default;
};

enum class SkyKind { Color, Gradient, Texture };
enum class ToneMapping { None, Aces, Agx };

// Settings of the whole scene. The one with the lowest entity index is used; without one, the defaults here.
struct Environment {
    SkyKind sky = SkyKind::Gradient;
    Color sky_color{44, 112, 216, 255};  // Color: everywhere. Gradient: above
    Color horizon_color{190, 220, 250, 255};  // Gradient: at eye level
    Color ground_color{170, 196, 220, 255};  // Gradient: below; near the horizon colour it looks like haze
    AssetId sky_texture;  // Texture: manifest type "image" with the width of 360 degrees, usage "hdr" or "color"
    float sky_rotation = 0.0f;  // turns the texture about y
    float sky_intensity = 1.0f;  // brightness of the background and of the light from the sky
    // Clouds before the sky, in the light of the brightest DirectionalLight. The light from the sky follows them.
    float clouds = 0.0f;  // 0: none, 1: the whole sky
    Color cloud_color;  // in the light, multiplied with sky_intensity
    float cloud_darkness = 0.5f;  // 0 to 1: how dark they are where they are thick
    float cloud_size = 2000.0f;  // metres of the large ones, one kilometre above
    float cloud_speed = 10.0f;  // metres per second, with the wind
    // Light that comes from everywhere: the sky, multiplied with this.
    Color ambient_color;
    float ambient_intensity = 1.0f;

    Color fog_color{190, 220, 250, 255};
    float fog_density = 0.0f;  // part of the light that is lost per metre: 1 - exp(-density * distance); 0: no fog
    float fog_start = 0.0f;  // no fog up to this distance
    float fog_height = 0.0f;  // height in the world up to which the fog is dense
    float fog_fade_height = 0.0f;  // metres above that in which it thins to a third; 0: the same at every height
    // How much of the sun and the lamps is seen in the fog; 1 is natural for white mist, 0: fog has only its colour.
    // With the graphics setting volumetric_fog, things cast their shadows into it.
    float fog_light = 0.0f;
    float fog_forward = 0.6f;  // 0: fog throws light to all sides, near 1: straight on, so it shines before the sun
    float fog_noise =
        0.0f;  // 0: even, 1: clouds with holes between them, which move with the wind. volumetric_fog only
    float fog_noise_size = 12.0f;  // metres

    // Light between surfaces, found in the picture itself: what is not in the picture has no effect. Each of them also
    // needs its graphics setting.
    float reflections = 0.0f;  // 1: smooth surfaces mirror what is in the picture, and the sky only elsewhere
    float contact_shadows = 0.0f;  // metres: shadows of the sun from things so close that the shadow maps miss them
    float bounce_light = 0.0f;  // 1: surfaces throw coloured light on others, and the sky shines in from its open side

    float exposure = 0.0f;  // in stops: +1 is twice as bright
    // Follows the brightness of the picture, as an eye does; `exposure` is added to it. In stops, compared with 0.
    bool auto_exposure = false;
    float auto_exposure_min = -2.0f;
    float auto_exposure_max = 2.0f;
    float auto_exposure_speed = 1.5f;  // per second; 1: two thirds of the way in one second
    ToneMapping tone_mapping = ToneMapping::Aces;

    // Colours of the finished picture.
    float temperature = 0.0f;  // -1 cold to 1 warm
    float tint = 0.0f;  // -1 green to 1 magenta
    float contrast = 1.0f;
    float saturation = 1.0f;  // 0: gray
    Vec3 lift;  // added to the dark parts, red, green and blue; 0.02 is a lot
    Vec3 gamma{1.0f, 1.0f, 1.0f};  // above 1 brightens the middle
    Vec3 gain{1.0f, 1.0f, 1.0f};  // multiplies the bright parts
    float vignette = 0.0f;  // 0 to 1: darker corners
    float grain = 0.0f;  // 0 to 1: grain of film
    bool operator==(const Environment&) const = default;
};

// A box of fog that lies somewhere: mist over a pond, dust in a room, smoke above a fire. Turns and grows with the
// entity. Only with the graphics setting volumetric_fog; the 32 closest in the picture count.
struct FogVolume {
    bool active = true;
    Vec3 size{10.0f, 2.0f, 10.0f};  // metres, the entity is in the middle
    float density = 0.1f;  // as fog_density of the Environment, to which it is added
    Color color{190, 220, 250, 255};  // in the light of the sky; that of lamps and the sun is added, see fog_light
    float softness = 1.0f;  // metres in which it fades out at its sides
    bool operator==(const FogVolume&) const = default;
};

enum class ParticleBlend {
    Alpha,  // covers what is behind: smoke, dust, water
    Additive  // adds light: fire, sparks
};

// Many small pictures that face the camera and live for a short time. They move by the rules below and touch nothing.
// SceneRenderer3D::step moves them, so they stand still while the game is paused. The same scene and the same steps
// always give the same picture.
struct ParticleEmitter3D {
    bool active = true;  // false: no new ones; the others live on
    float rate = 20.0f;  // new ones per second
    int burst = 0;  // so many at once, when the emitter appears and each time `trigger` changes
    int trigger = 0;
    int max_particles = 1000;
    int seed = 0;  // 0: another one for each entity
    bool local_space = false;  // true: they move along with the entity

    // At birth. Directions and the box turn with the entity.
    Vec3 box;  // size of the box in which they appear; 0: a point
    Vec3 direction{0.0f, 1.0f, 0.0f};
    float spread = 20.0f;  // largest angle away from the direction
    float speed = 1.0f;  // metres per second
    float speed_random = 0.0f;  // 0 to 1: part that differs from particle to particle, also for the next two
    float lifetime = 1.0f;  // seconds
    float lifetime_random = 0.0f;
    float size_random = 0.0f;

    // Later. World directions.
    float gravity = 0.0f;  // metres per second squared, downwards; negative rises
    float drag = 0.0f;  // per second: how fast a particle takes the speed of the wind; 0: never
    Vec3 wind;  // metres per second

    // From birth to end.
    float size_start = 0.2f;  // metres
    float size_end = 0.2f;
    Color color_start;
    Color color_end{255, 255, 255, 0};
    float fade_in = 0.1f;  // part of the life until it has its full colour
    float intensity = 1.0f;  // brightness of the colour, like emissive_strength of a material
    float spin = 0.0f;  // degrees per second, to both sides
    float stretch = 0.0f;  // seconds: makes a particle as much longer as it moves in this time, for sparks and rain

    AssetId texture;  // manifest type "image"; empty: a soft dot
    ParticleBlend blend = ParticleBlend::Alpha;
    bool lit = false;  // true: `color` is that of a surface in the light of the sky and the sun
    float softness = 0.2f;  // metres: fades out in front of things instead of cutting into them; 0: hard
    bool operator==(const ParticleEmitter3D&) const = default;
};

// Rain, wet surfaces and wind of the whole scene. The one with the lowest entity index is used. Without one it is dry, and
// what has a wind in its material moves in a wind with the values here.
struct Weather {
    float rain = 0.0f;  // 0 to 1: rings on water and in puddles
    float wetness = 0.0f;  // 0 to 1: how wet everything is that has no roof above it
    float puddles = 0.0f;  // 0 to 1: how full they are, on materials that can hold them
    float wind_direction = 0.0f;  // degrees about y: where it blows to, as an entity turned by it looks
    float wind_speed = 2.0f;  // metres per second
    float wind_gusts = 0.5f;  // 0 to 1
    float gust_size = 15.0f;  // metres
    bool operator==(const Weather&) const = default;
};

// Plants with a wind in their material bend away from it, such as grass from people who walk through it.
struct PlantBender {
    float radius = 0.6f;  // metres
    float strength = 1.0f;
    bool operator==(const PlantBender&) const = default;
};

// A picture on top of solid things: tracks, stains, leaves on the ground, posters. It is thrown along the entity's -y
// onto everything solid in a box around the entity, and gets the same light. Not on transparent things and water.
struct Decal {
    AssetId material;  // manifest type "material"; the alpha of its base colour says where the picture is
    Vec3 size{1.0f, 0.5f, 1.0f};  // metres of the box; y is how deep it reaches
    Color color = {};
    int order = 0;  // higher ones lie on top
    float max_angle = 60.0f;  // degrees; steeper surfaces inside of the box get nothing
    float draw_distance = 40.0f;  // metres; fades out before; 0: no limit
    bool visible = true;
    bool operator==(const Decal&) const = default;
};

// A level surface of water with waves. The entity's place is its middle, and y its height without waves; it turns about y
// only. The shore is where the land comes through it, so the land goes on below. Waves are made in the world, so pieces
// of water with equal waves fit together. What the height is at a place: water.hpp.
struct Water {
    Vec2 size{50.0f, 50.0f};  // metres along x and z
    Color color{58, 74, 56, 255};  // of deep water
    float clearness = 1.5f;  // metres that one sees into it
    float roughness = 0.04f;
    float wave_height = 0.1f;  // metres between the lowest and the highest place; 0: only ripples
    float wave_length = 5.0f;  // metres, of the longest waves
    float wave_direction = 0.0f;  // degrees about y: where they run to, as an entity turned by it looks
    float wave_speed = 1.0f;  // 1: as fast as real ones
    float ripples = 0.4f;  // 0 to 1: strength of the small ones
    Vec2 flow = {};  // metres per second along x and z of the world: a river
    float foam = 0.3f;  // 0 to 1: at the shore and on high waves
    float shore = 0.08f;  // metres of depth over which the edge fades in
    float refraction = 0.5f;  // 0 to 1: how much the waves move what is below
    bool operator==(const Water&) const = default;
};

// Makes rings on water while it moves in it, such as a boat, a swimmer or a duck. Only to look at.
struct WaterDisturber {
    float radius = 0.4f;  // metres
    float strength = 1.0f;
    bool operator==(const WaterDisturber&) const = default;
};

class ComponentRegistry;
void register_render3d_components(ComponentRegistry& components);

}  // namespace maze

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
    bool operator==(const Camera3D&) const = default;
};

// Model: the file named by `model`. The others need no file and fit in a box of 1 metre around the entity's position.
// Plane: flat, faces up. Cylinder and Capsule stand upright; the capsule is 2 metres high.
enum class MeshShape { Model, Box, Sphere, Plane, Cylinder, Capsule };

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
    Color sky_color{110, 160, 220, 255};  // Color: everywhere. Gradient: above
    Color horizon_color{200, 215, 230, 255};  // Gradient: at eye level
    Color ground_color{90, 85, 80, 255};  // Gradient: below
    AssetId sky_texture;  // Texture: manifest type "image" with the width of 360 degrees, usage "hdr" or "color"
    float sky_rotation = 0.0f;  // turns the texture about y
    float sky_intensity = 1.0f;  // brightness of the background and of the light from the sky
    // Light that comes from everywhere: the sky, multiplied with this.
    Color ambient_color;
    float ambient_intensity = 1.0f;

    Color fog_color{200, 215, 230, 255};
    float fog_density = 0.0f;  // part of the light that is lost per metre: 1 - exp(-density * distance); 0: no fog
    float fog_start = 0.0f;  // no fog up to this distance

    float exposure = 0.0f;  // in stops: +1 is twice as bright
    ToneMapping tone_mapping = ToneMapping::Aces;
    bool operator==(const Environment&) const = default;
};

class ComponentRegistry;
void register_render3d_components(ComponentRegistry& components);

}  // namespace maze

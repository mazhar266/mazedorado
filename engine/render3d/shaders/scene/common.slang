// Shared by the shaders of the scene renderer. The C++ side is in src/scene_shared.hpp; both must agree.
static const float PI = 3.14159265358979;

static const uint kObjectReceivesShadows = 1;
static const uint kObjectMirrored = 2;
static const uint kObjectPartly = 4;          // dissolves with the distance, or into another level of detail
static const uint kObjectDecal = 8;           // lies on what is there; `previous` is the way back into its box

static const uint kMaterialNormalMap = 1;
static const uint kMaterialMask = 2;
static const uint kMaterialBlend = 4;
static const uint kMaterialBaseColorMap = 8;
static const uint kMaterialMetallicRoughnessMap = 16;
static const uint kMaterialOcclusionMap = 32;
static const uint kMaterialEmissiveMap = 64;
static const uint kMaterialMissing = 128;     // plain magenta
static const uint kMaterialHashed = 256;      // the opacity is noise
static const uint kMaterialLeaves = 512;      // holes that keep their size in the distance, with soft edges
static const uint kMaterialDetail = 1024;
static const uint kMaterialDetailNormal = 2048;
static const uint kMaterialTranslucencyMap = 4096;
static const uint kMaterialHeightMap = 8192;
static const uint kMaterialStrandsAlongU = 16384;
static const uint kMaterialMaskMap = 32768;   // ground
static const uint kMaterialWeightsFromColor = 65536;
static const uint kMaterialOwnOpacity = 131072;  // the alpha of the vertices means something else
static const uint kMaterialOwnColor = 262144;    // their colour also
static const uint kMaterialLayer = 1u << 20;     // << 3 * layer + 0: picture, 1: normals, 2: packed

static const uint kNearOcclusion = 1;
static const uint kNearSun = 2;
static const uint kNearOpen = 4;
static const uint kNearGlow = 8;

static const uint kMaxDirectionalLights = 4;
static const uint kMaxCascades = 4;

struct DirectionalLight {
    float4 direction; // towards the light; w: 1 if it has the cascaded shadows
    float4 color;     // lux * exposure
};

struct Frame {
    float4x4 view_projection;     // with the shift for temporal anti-aliasing, as all geometry is drawn
    float4x4 inverse_view_projection;
    float4x4 steady_view_projection;          // without that shift
    float4x4 previous_steady_view_projection; // of the last frame
    float4x4 view;
    float4x4 projection;          // with the shift
    float4 camera;                // position; w: 1 for an orthographic camera
    float4 forward;               // w: exposure as a factor
    float4 size;                  // of the picture in pixels, and 1 / size
    float4 fog;                   // colour * exposure; w: density
    float4 ambient;               // colour of the light from the sky * exposure; w: last level of the specular cube
    float4 cluster;               // slice = log2(depth) * x + y; z, w: size of a cluster in pixels
    uint4 cluster_count;          // x, y, z; w: longest list
    float fog_start;
    uint light_count;
    uint directional_count;
    uint cascade_count;
    uint shadow_filter;           // 0: 1 sample, 1: 3x3, 2: 5x5
    uint number;                  // of the frame
    float mip_bias;
    float sun_shadow_size;        // pixels
    float local_shadow_size;
    uint near_light;              // kNear...: which parts of near_shade and near_glow in light.slang are valid
    uint quick_fog;               // 1: one look into the volume of the fog instead of four, see fog.slang
    float unused;
    DirectionalLight directional[kMaxDirectionalLights];
    float4x4 cascades[kMaxCascades]; // world to texture (x, y) and depth
    float4 cascade_texel;            // metres per shadow pixel
    float4 fog_shape;                // x: height of the fog, y: 1 / metres in which it thins above; 0: the same everywhere,
                                     // z: how much of its light goes straight on, 0 to 1
    float4 fog_cells;                // slice = log2(depth) * x + y, z: end of the volume in metres; 0: there is none,
                                     // w: end of the first slice
    float4 fog_sun;                  // light of directional[0] in the fog * exposure; w: 1 if there is any
};

struct Light {                    // point or spot
    float3 position;
    float range;
    float3 color;                 // candela * exposure
    float spot_scale;             // 0: point light
    float3 direction;             // where a spot light shines
    float spot_offset;
    int shadow;                   // first element in shadow_views; -1: none
    float cone_cos;               // of the outer angle, for culling
    float cone_sin;
    float unused;
};

struct ShadowView {
    float4x4 world_to_atlas;      // x, y: place in the atlas after the division by w, z: depth
    float4 area;                  // of the tile: smallest and largest place that may be read
    float texel;                  // metres per shadow pixel at a distance of 1 metre
    float3 unused;
    float4 unused2[2];
};

struct Object {
    float4 world[3];              // rows
    float4 previous[3];
    float4 color;                 // linear
    uint skin;                    // first row in `skins`, 3 per joint; ~0: none
    uint previous_skin;
    uint flags;
    float wetness;                // at least
    float fade_end;               // metres from the camera; nothing is left there. 0: no end
    float fade_scale;             // 1 / metres in which it dissolves before
    float level_start;            // of detail: metres from which this model is drawn; 0: from the camera on
    float level_end;              // from which another one is; 0: none
};

float3 decode_octahedral(float2 e) {
    float3 n = float3(e, 1.0 - abs(e.x) - abs(e.y));
    float t = max(-n.z, 0.0);
    n.x += n.x >= 0.0 ? -t : t;
    n.y += n.y >= 0.0 ? -t : t;
    return normalize(n);
}

float2 encode_octahedral(float3 n) {
    n /= abs(n.x) + abs(n.y) + abs(n.z);
    float2 e = n.xy;
    if (n.z < 0.0) e = (1.0 - abs(n.yx)) * float2(n.x >= 0.0 ? 1.0 : -1.0, n.y >= 0.0 ? 1.0 : -1.0);
    return e;
}

float3 srgb_from_linear(float3 c) {
    return select(c <= 0.0031308, c * 12.92, 1.055 * pow(max(c, 1e-8), 1.0 / 2.4) - 0.055);
}

float luminance(float3 c) { return dot(c, float3(0.2126, 0.7152, 0.0722)); }

float square(float x) { return x * x; }

// Noise that looks even in every small neighbourhood (Jimenez 2014).
float gradient_noise(float2 pixel) { return frac(52.9829189 * frac(dot(pixel, float2(0.06711056, 0.00583715)))); }

// Depth is reversed: near at 1. Distance along the view direction, for both kinds of camera.
float linear_depth(float depth, float4x4 projection) {
    // z_clip = a * z + b and w_clip = c * z + d, with z = -distance
    float a = projection[2][2], b = projection[2][3], c = projection[3][2], d = projection[3][3];
    float denominator = depth * c - a;
    return abs(denominator) < 1e-12 ? 1e9 : (depth * d - b) / denominator;
}

// One triangle over the whole picture.
struct Fullscreen {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};
Fullscreen fullscreen_triangle(uint vertex, float depth) {
    Fullscreen output;
    output.uv = float2((vertex << 1) & 2, vertex & 2);
    output.position = float4(output.uv.x * 2.0 - 1.0, 1.0 - output.uv.y * 2.0, depth, 1.0);
    return output;
}

// Surfaces that are not covered by the model of glTF: skin, hair, eyes, cloth, leaves, clear coats. All functions are for
// light that gives 1 lux on a surface that faces it, like reflect_light in brdf.slang, but with the cosine included.
// Include it after brdf.slang.

static const uint kSkin = 1;
static const uint kHair = 2;
static const uint kEye = 3;
static const uint kCloth = 4;
static const uint kFoliage = 5;
static const uint kGround = 6;

struct Rich {
    uint kind;
    float3 albedo;            // colour of the scattered part, for light that comes through
    float3 soft_normal;       // skin: the normal without the finest bumps, for red light
    float3 spread;            // skin and eyes: how far light goes around the edge, per colour, 0 to 1
    float3 through;           // part of the light from behind that comes out here
    float through_sky;        // the same for light of the sky, times `through`
    float3 strand;            // hair: along the strand, from the root to the tip
    float3 second;            // hair: tint of the second highlight
    float strand_alpha;
    float behind;             // hair: how much of the light from behind comes through all of it
    float3 sheen;
    float sheen_roughness;
    float sheen_missing;      // part of the light that the sheen leaves for what is below it
    float coat;               // part of the pixel with a clear layer
    float coat_alpha;
    float3 coat_normal;
};

// Light that goes around the edge of the lit side, as if it had travelled through the material. `spread` 0 is the usual
// cosine. The sum over all directions stays the same.
float3 soft_cosine(float3 cosine, float3 spread) {
    float3 n = 1.0 + spread;
    return pow(saturate((cosine + spread) / n), n) * (2.0 + spread) / (2.0 * n);
}

float charlie(float normal_half, float roughness) {
    float power = 1.0 / max(roughness * roughness, 0.03);
    float sine2 = max(1.0 - normal_half * normal_half, 0.0078);
    return (2.0 + power) * pow(sine2, power * 0.5) / (2.0 * PI);
}
// Part of an even white sky that a sheen gives back (a fit to the integral, 2% off at most places).
float sheen_from_sky(float normal_view, float roughness) {
    float c = 1.0 - normal_view, r = clamp(roughness, 0.2, 1.0);
    float a = 0.6287 + c * (0.8239 + c * (-3.3136 + c * 2.0325)) + r * (-1.4931 + c * (-1.0209 + c * 0.9572)) +
              r * r * (0.53 + 0.262 * c) + (-1.6726 + c * (2.4373 - 0.6259 * c)) / r;
    return min(exp(a), 1.0);
}

float gaussian(float width, float x) { return exp(-0.5 * x * x / (width * width)) / (2.50663 * width); }
float fresnel_hair(float cosine) { return 0.0465 + 0.9535 * pow(1.0 - saturate(cosine), 5.0); }

// Three ways of light through a strand: reflected at its surface, straight through it, and reflected at the back of its
// inside. The first is white, the others take the colour of the hair and lie a little apart. After Marschner 2003 with
// the simple shapes from Karis' "Physically based hair shading in Unreal" (SIGGRAPH course 2016).
float3 reflect_hair(Rich r, float3 normal, float3 to_camera, float3 to_light, float visible) {
    float3 t = r.strand;
    float sin_light = dot(t, to_light), sin_view = dot(t, to_camera);
    float cos_difference = cos(0.5 * abs(asin(clamp(sin_view, -1.0, 1.0)) - asin(clamp(sin_light, -1.0, 1.0))));
    float3 light_across = to_light - sin_light * t, view_across = to_camera - sin_view * t;
    float cos_around = dot(light_across, view_across) /
                       sqrt(dot(light_across, light_across) * dot(view_across, view_across) + 1e-4);
    float cos_half = sqrt(saturate(0.5 + 0.5 * cos_around));
    float sum = sin_light + sin_view;
    static const float kTilt = 0.035;  // of the scales on a strand, radians
    float width = r.strand_alpha;

    // Light from behind has passed the hair and the head before it gets here, except at the outline, where it only grazes
    // them. Weak and narrow, because whole strips of hair lie flat to the line of sight. From the side of the camera
    // nothing changes.
    float outline = 0.2 * pow(1.0 - saturate(dot(normal, to_camera)), 8.0);
    float passes = lerp(1.0, max(r.behind, outline), saturate(-1.6 * dot(to_camera, to_light)));

    float3 light = 0.0;
    light += gaussian(width * 1.4142 * max(cos_half, 0.2), sum + 2.0 * kTilt) * 0.25 * cos_half *
             fresnel_hair(sqrt(saturate(0.5 + 0.5 * dot(to_camera, to_light)))) *
             passes;
    float f = fresnel_hair(cos_difference * 0.5);
    float3 dark = pow(max(r.albedo, 1e-3), 0.8 / max(cos_difference, 0.1));
    light += gaussian(width * 2.0, sum - 4.0 * kTilt) * exp(17.0 * cos_around - 16.78) * square(1.0 - f) * f * dark *
             r.second * 4.0;
    float a = 1.0 / (1.19 / max(cos_difference, 0.1) + 0.36 * cos_difference);
    float h = cos_half * (1.0 + a * (0.6 - 0.8 * cos_around));
    f = fresnel_hair(cos_difference * sqrt(saturate(1.0 - h * h)));
    float3 thin = pow(max(r.albedo, 1e-3), 0.5 * sqrt(max(1.0 - square(h * a), 0.0)) / max(cos_difference, 0.1));
    light += gaussian(width * 0.7071, sum - kTilt) * exp(-3.65 * cos_around - 3.98) * square(1.0 - f) * thin * r.behind;
    light *= visible;

    // Light that has met many strands: soft, and more colourful the deeper it comes from.
    float3 across = normalize(to_camera - t * sin_view + normal * 0.6);
    float wrapped = saturate((dot(across, to_light) + 0.6) / square(1.6));
    float3 tint = pow(max(r.albedo / max(luminance(r.albedo), 1e-3), 1e-3), 1.0 - visible);
    light += sqrt(max(r.albedo, 0.0)) * tint * (wrapped * visible / PI) * 0.5;
    return light;
}

// What a surface sends to the camera. `cosine`: between normal and light, `flat_cosine`: the same for the triangle
// without bumps; below 0 the light comes from behind. `visible`: 0 in shadow. The mirrored part of the model of glTF
// stays as it is.
float3 reflect_rich(Rich r, Surface s, float3 to_light, float cosine, float flat_cosine, float visible) {
    if (r.kind == kHair) return reflect_hair(r, s.normal, s.to_camera, to_light, visible);
    float3 result = 0.0;
    float front = saturate(cosine);
    float3 half_way = normalize(s.to_camera + to_light);
    float light_half = saturate(dot(to_light, half_way));
    float grazing = pow(1.0 - light_half, 5.0);

    // Scattered light.
    if (r.kind == kSkin || r.kind == kEye) {
        // Red light has forgotten the small bumps, blue light has not.
        float soft = dot(r.soft_normal, to_light);
        float3 cosines = float3(lerp(cosine, soft, 0.85), lerp(cosine, soft, 0.45), lerp(cosine, soft, 0.15));
        // It also goes into the edge of a shadow.
        float3 lit = pow(visible, 1.0 / (1.0 + 2.5 * r.spread));
        result += s.diffuse / PI * soft_cosine(cosines, r.spread) * lit;
    } else {
        result += s.diffuse / PI * (front * visible);
    }

    // Mirrored light.
    if (front > 0.0 && visible > 0.0) {
        float normal_half = saturate(dot(s.normal, half_way));
        // Surfaces that were made duller than 4% also reflect less when light comes in flat.
        float flat_part = grazing * saturate(max(max(s.specular.r, s.specular.g), s.specular.b) * 25.0);
        float3 fresnel = s.specular + (1.0 - s.specular) * flat_part;
        float shape = ggx(normal_half, s.alpha) * smith(s.normal_view, front, s.alpha);
        if (r.kind == kSkin) {
            // The oil on it is smoother than the skin, and lies on part of it.
            float smooth_alpha = max(s.alpha * 0.45, 0.02), rough_alpha = min(s.alpha * 1.35, 1.0);
            shape = 0.8 * ggx(normal_half, rough_alpha) * smith(s.normal_view, front, rough_alpha) +
                    0.2 * ggx(normal_half, smooth_alpha) * smith(s.normal_view, front, smooth_alpha);
        }
        float3 mirrored = fresnel * shape * s.boost;
        if (r.sheen_missing < 1.0) {
            float3 soft = r.sheen * charlie(normal_half, r.sheen_roughness) /
                          (4.0 * max(front + s.normal_view - front * s.normal_view, 1e-3));
            result = result * r.sheen_missing + (mirrored * r.sheen_missing + soft) * (front * visible);
        } else {
            result += mirrored * (front * visible);
        }
    }

    // Light from behind: scattered on its way, and more of it when one looks towards the light.
    if (any(r.through > 0.0)) {
        float behind = saturate(-flat_cosine * 0.8 + 0.2);
        if (r.kind == kFoliage) behind = 0.35 + 0.65 * behind;  // a card stands for leaves that lie in all directions
        float towards = square(square(saturate(dot(-to_light, s.to_camera))));
        result += r.through * (behind * (0.8 + 1.2 * towards) * visible / PI);
    }

    if (r.coat > 0.0) {
        float normal_light = saturate(dot(r.coat_normal, to_light));
        float normal_view = max(dot(r.coat_normal, s.to_camera), 1e-3);
        float fresnel = r.coat * (0.04 + 0.96 * grazing);
        float shape = ggx(saturate(dot(r.coat_normal, half_way)), r.coat_alpha) * smith(normal_view, normal_light, r.coat_alpha);
        result = result * (1.0 - fresnel) + fresnel * shape * normal_light * visible;
    }
    return result;
}

// How far around its lit side this surface can show light, as a cosine. Light further behind it is left out.
float rich_limit(Rich r) {
    if (r.kind == kHair || any(r.through > 0.0)) return -2.0;
    return -max(max(r.spread.x, r.spread.y), r.spread.z);
}

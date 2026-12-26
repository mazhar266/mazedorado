// How a surface reflects light: the metallic-roughness model of glTF with a GGX distribution. Light that bounces more
// than once between the small facets is added (Fdez-Aguera 2019), so a rough white metal stays white, and what is
// reflected at the surface is taken away from the diffuse part. So a surface never gives back more than it gets.
struct Surface {
    float3 normal;
    float3 to_camera;
    float3 diffuse;        // colour of the part that is scattered below the surface, without the mirrored part
    float3 specular;       // reflected when looking straight on it
    float3 single;         // part of an even white sky that is reflected with one bounce
    float3 multiple;       // and with more
    float3 boost;          // of the direct light, for those bounces
    float alpha;           // roughness * roughness
    float normal_view;
};

Surface make_surface(float3 base, float metallic, float alpha, float3 normal, float3 to_camera, float normal_view,
                     float2 table) {
    Surface s;
    s.normal = normal;
    s.to_camera = to_camera;
    s.alpha = alpha;
    s.normal_view = normal_view;
    s.specular = lerp(0.04, base, metallic);
    s.single = s.specular * table.x + table.y;
    float missing = 1.0 - (table.x + table.y);
    float3 average = s.specular + (1.0 - s.specular) / 21.0;
    s.multiple = s.single * average / (1.0 - missing * average) * missing;
    float3 whole = s.single + s.multiple;
    s.boost = whole / max(s.single, 1e-4);
    s.diffuse = base * (1.0 - metallic) * (1.0 - whole);
    return s;
}

float ggx(float normal_half, float alpha) {
    float a2 = alpha * alpha;
    float d = (normal_half * a2 - normal_half) * normal_half + 1.0;
    return a2 / (PI * d * d);
}
// Smith, correlated; includes 1 / (4 * normal_light * normal_view).
float smith(float normal_view, float normal_light, float alpha) {
    float a2 = alpha * alpha;
    float v = normal_light * sqrt((normal_view - a2 * normal_view) * normal_view + a2);
    float l = normal_view * sqrt((normal_light - a2 * normal_light) * normal_light + a2);
    return 0.5 / max(v + l, 1e-6);
}

// Reflected radiance for light that gives 1 lux on a surface that faces it, before the cosine.
float3 reflect_light(Surface s, float3 to_light, float normal_light) {
    float3 half_way = normalize(s.to_camera + to_light);
    float normal_half = saturate(dot(s.normal, half_way));
    float light_half = saturate(dot(to_light, half_way));
    float f = pow(1.0 - light_half, 5.0);
    float3 fresnel = s.specular + (1.0 - s.specular) * f;
    float3 mirrored = fresnel * (ggx(normal_half, s.alpha) * smith(s.normal_view, normal_light, s.alpha)) * s.boost;
    return s.diffuse / PI + mirrored;
}

// `diffuse_light` and `specular_light`: mean radiance around the normal and around the mirrored direction.
float3 reflect_sky(Surface s, float3 diffuse_light, float3 specular_light) {
    return s.single * specular_light + (s.multiple + s.diffuse) * diffuse_light;
}

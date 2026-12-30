// Decides on the graphics card which of the standing objects a view sees, and with which level of detail. The rules are
// those of Extractor::place in scene_extract.cpp; both must agree. The C++ side is scene_field.hpp.
struct View {
    float4 planes[6];     // the normals point inside
    float3 camera;
    float pixels;         // per metre at a distance of 1 metre; of an orthographic camera at any distance
    float lod_pixels;
    float min_pixels;
    float near_plane;
    uint flags;           // 1: orthographic, 2: shadow map
    float3 light;         // shadow map of a point or spot light: nothing further than `range` counts
    float range;          // 0: no limit
    uint count;
    float shadow_texel;   // metres per pixel of a shadow map; the largest error of a mesh in it
    uint2 unused;
};
struct Object {
    float3 center;
    uint group;
    float3 half_size;
    float scale;          // largest, for the error of the levels
    float draw_distance;  // 0: no limit
    uint flags;           // 1: is there, 2: casts shadows
    float level_start;    // drawn between these distances from the camera, 0: no limit; see part_of in scene.slang
    float level_end;
};
struct Group {
    uint first_command;   // one for each level
    uint lods;
    uint first_place;     // in `visible`; `room` places for each level
    uint room;
    float error[8];
};
struct Command {
    uint index_count;
    uint instance_count;
    uint first_index;
    int vertex_offset;
    uint first_instance;
};
ConstantBuffer<View> view : register(b0, space1);
StructuredBuffer<Object> objects : register(t0, space1);
StructuredBuffer<Group> groups : register(t1, space1);
RWStructuredBuffer<Command> commands : register(u0, space1);
RWStructuredBuffer<uint> visible : register(u1, space1);
RWStructuredBuffer<uint> levels : register(u2, space1);  // of the last picture, ~0: none

float distance_to(Object o, float3 p) { return length(max(abs(p - o.center) - o.half_size, 0.0)); }

[shader("compute")]
[numthreads(64, 1, 1)]
void cullMain(uint3 id : SV_DispatchThreadID) {
    if (id.x >= view.count) return;
    Object o = objects[id.x];
    bool shadow = (view.flags & 2) != 0;
    uint needed = shadow ? 3 : 1;
    bool seen = (o.flags & needed) == needed;
    float distance = distance_to(o, view.camera);
    if (o.draw_distance > 0.0 && distance > o.draw_distance) seen = false;
    // The shader of the vertices knows exactly from where to where; this is a little more.
    if (o.level_end > 0.0 && distance > o.level_end) seen = false;
    if (o.level_start > 0.0 && length(abs(view.camera - o.center) + o.half_size) < o.level_start * 0.9) seen = false;
    for (uint i = 0; i < 6; ++i) {
        float4 p = view.planes[i];
        if (dot(p.xyz, o.center) + p.w + dot(abs(p.xyz), o.half_size) < 0.0) seen = false;
    }
    if (view.range > 0.0 && distance_to(o, view.light) > view.range) seen = false;

    Group group = groups[o.group];
    uint level = 0;
    if (shadow) {
        if (!seen) return;
        while (level + 1 < group.lods && group.error[level + 1] * o.scale < view.shadow_texel) ++level;
    } else {
        float detail = (view.flags & 1) != 0 ? view.pixels : view.pixels / max(distance, view.near_plane);
        if (2.0 * length(o.half_size) * detail < view.min_pixels) seen = false;
        float scale = o.scale * detail;
        uint last = levels[id.x];
        bool known = last != ~0u;
        level = known ? min(last, group.lods - 1) : 0;
        while (level > 0 && group.error[level] * scale >= view.lod_pixels) --level;
        while (level + 1 < group.lods && group.error[level + 1] * scale < view.lod_pixels * (known ? 0.75 : 1.0)) ++level;
        levels[id.x] = level;
        if (!seen) return;
    }
    uint place;
    InterlockedAdd(commands[group.first_command + level].instance_count, 1, place);
    visible[group.first_place + level * group.room + place] = id.x;
}

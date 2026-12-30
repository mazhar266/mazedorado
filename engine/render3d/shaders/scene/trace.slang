// Follows rays through the depth of the picture. Include it after `frame`. What is not in the picture, or hidden behind
// something, cannot be found: callers need another answer for that.
struct ScreenHit {
    float2 uv;          // where it was found
    float confidence;   // 0: nothing found; less than 1 near the edges of the picture and at the end of the ray
    float distance;     // metres along the ray
};

// `origin` and `direction` in the world. `thick`: how deep things are behind their front, in metres; more finds more, but
// also things that the ray really passes behind. `shift` 0 to 1: moves the samples, against visible steps.
ScreenHit trace_screen(Texture2D<float> depth_picture, float3 origin, float3 direction, float reach, uint steps,
                       float thick, float shift) {
    ScreenHit hit;
    hit.uv = 0.0;
    hit.confidence = hit.distance = 0.0;
    bool flat = frame.camera.w > 0.0;
    float depth0 = dot(origin - frame.camera.xyz, frame.forward.xyz), slope = dot(direction, frame.forward.xyz);
    // Not behind the camera.
    float near = flat ? 0.0 : 0.05;
    float length = slope < 0.0 ? min(reach, (depth0 - near) / -slope * 0.99) : reach;
    if (length <= 0.0 || depth0 <= near) return hit;

    float4 a = mul(frame.view_projection, float4(origin, 1.0));
    float4 b = mul(frame.view_projection, float4(origin + direction * length, 1.0));
    float2 uv0 = float2(a.x, -a.y) / a.w * 0.5 + 0.5, uv1 = float2(b.x, -b.y) / b.w * 0.5 + 0.5;
    float2 way = uv1 - uv0;
    // Up to the edge of the picture.
    float2 room = select(way > 0.0, (1.0 - uv0) / max(way, 1e-6), select(way < 0.0, uv0 / max(-way, 1e-6), 1e6));
    float end = min(min(room.x, room.y), 1.0);
    if (end <= 0.0) return hit;
    float pixels = max(abs(way.x) * frame.size.x, abs(way.y) * frame.size.y) * end;
    if (pixels < 1.0) return hit;
    uint count = min(steps, uint(ceil(pixels)));

    // Straight in the picture; 1 / depth changes evenly there, or the depth itself without perspective.
    float2 k = flat ? float2(depth0, depth0 + slope * length) : float2(1.0 / a.w, 1.0 / b.w);
    float before = 0.0, depth_before = depth0;
    float hidden = 0.0;  // distance of the thing that the ray is behind at the moment; 0: of none
    for (uint i = 0; i < count; ++i) {
        // Short steps first: what is close is seen best.
        float part = (float(i) + max(shift, 0.05)) / float(count);
        float t = min(max(part * lerp(part, 1.0, 0.25), (float(i) + 1.0) / pixels), 1.0) * end;
        float at = lerp(k.x, k.y, t);
        float depth = flat ? at : 1.0 / at;
        float2 uv = uv0 + way * t;
        float found = linear_depth(depth_picture.Load(int3(int2(uv * frame.size.xy), 0)), frame.projection);
        float close = min(depth, depth_before), away = max(depth, depth_before);
        float room_behind = thick + 0.01 * found;
        if (away >= found && close <= found + room_behind) {
            // The exact place, by halving.
            float low = before, high = t;
            for (uint n = 0; n < 5; ++n) {
                float middle = (low + high) * 0.5;
                float m = lerp(k.x, k.y, middle);
                float2 there = uv0 + way * middle;
                float scene = linear_depth(depth_picture.Load(int3(int2(there * frame.size.xy), 0)), frame.projection);
                if ((flat ? m : 1.0 / m) >= scene) high = middle; else low = middle;
            }
            float m = lerp(k.x, k.y, high);
            depth = flat ? m : 1.0 / m;
            uv = uv0 + way * high;
            found = linear_depth(depth_picture.Load(int3(int2(uv * frame.size.xy), 0)), frame.projection);
            // Did it really go into the front of the thing, or does it pass behind its edge? Then it goes on.
            if (depth - found <= 0.02 + 0.015 * found) {
                hit.uv = uv;
                hit.distance = abs(slope) > 1e-3 ? (depth - depth0) / slope : length * high;
                float2 edge = min(uv, 1.0 - uv);
                hit.confidence = saturate(min(edge.x, edge.y) * 12.0) * saturate((1.0 - hit.distance / reach) * 5.0);
                return hit;
            }
        }
        if (close > found + room_behind) {
            // It comes out behind something else: so it went into that while it was hidden, and what is seen here is close
            // to the place.
            if (hidden > 0.0 && found > hidden + room_behind * 2.0) {
                hit.uv = uv;
                hit.distance = abs(slope) > 1e-3 ? (found - depth0) / slope : length * t;
                float2 edge = min(uv, 1.0 - uv);
                hit.confidence = 0.8 * saturate(min(edge.x, edge.y) * 12.0) *
                                 saturate((1.0 - hit.distance / reach) * 5.0);
                return hit;
            }
            hidden = found;
        } else {
            hidden = 0.0;
        }
        before = t;
        depth_before = depth;
    }
    return hit;
}

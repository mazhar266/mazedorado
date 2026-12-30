// Places from the depth of the picture, seen from the camera: x to the right, y up, z backwards. Include it after `frame`
// and `depth_picture`.
float depth_at(int2 pixel) {
    pixel = clamp(pixel, 0, int2(frame.size.xy) - 1);
    return linear_depth(depth_picture.Load(int3(pixel, 0)), frame.projection);
}
float3 view_point(int2 pixel, float distance) {
    float2 clip = (float2(pixel) + 0.5) * frame.size.zw * float2(2, -2) + float2(-1, 1);
    float w = frame.camera.w > 0.0 ? 1.0 : distance;
    float x = (clip.x * w - frame.projection[0][3] + frame.projection[0][2] * distance) / frame.projection[0][0];
    float y = (clip.y * w - frame.projection[1][3] + frame.projection[1][2] * distance) / frame.projection[1][1];
    return float3(x, y, -distance);
}
float3 point_at(int2 pixel) {
    pixel = clamp(pixel, 0, int2(frame.size.xy) - 1);
    return view_point(pixel, depth_at(pixel));
}
// The normal of the real surface, from the neighbours that lie on it.
float3 surface_normal(int2 pixel, float3 p) {
    float3 right = point_at(pixel + int2(1, 0)) - p, left = p - point_at(pixel - int2(1, 0));
    float3 below = point_at(pixel + int2(0, 1)) - p, above = p - point_at(pixel - int2(0, 1));
    int2 last = int2(frame.size.xy) - 1;  // at the edges of the picture one neighbour is missing
    float3 x = pixel.x == 0 || (abs(right.z) < abs(left.z) && pixel.x < last.x) ? right : left;
    float3 y = pixel.y == 0 || (abs(below.z) < abs(above.z) && pixel.y < last.y) ? below : above;
    return normalize(cross(y, x));
}
// How the depth changes from pixel to pixel, so that floors seen from the side count as one surface.
float2 depth_slope(int2 pixel, float distance) {
    float dx = depth_at(pixel + int2(1, 0)) - distance, dx2 = distance - depth_at(pixel - int2(1, 0));
    float dy = depth_at(pixel + int2(0, 1)) - distance, dy2 = distance - depth_at(pixel - int2(0, 1));
    int2 last = int2(frame.size.xy) - 1;
    return float2(pixel.x == 0 || (abs(dx) < abs(dx2) && pixel.x < last.x) ? dx : dx2,
                  pixel.y == 0 || (abs(dy) < abs(dy2) && pixel.y < last.y) ? dy : dy2);
}

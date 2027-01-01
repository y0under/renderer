#version 450

layout(location = 0) in vec4 currentClip;
layout(location = 1) in vec4 previousClip;
layout(location = 2) in vec3 localNormal;
layout(location = 3) in vec3 worldNormal;
layout(location = 4) in vec2 localUV;
layout(location = 5) flat in vec3 light;
layout(location = 6) flat in vec3 baseColor;
layout(location = 7) flat in uvec4 info;

layout(location = 0) out vec4 color;
layout(location = 1) out vec4 normalStatus;
layout(location = 2) out vec2 motion;
layout(location = 3) out uint objectID;

vec3 materialColor() {
    if (info.y == 1u) return baseColor; // uniform, independent of illumination
    if (info.y == 2u) {
        // A stationary pattern on the plane, with both straight and curved bands.
        float phase = float(info.w % 4096u) * 0.013;
        float u = localUV.x;
        float v = localUV.y;
        float bands = v < 0.5 ? (u + 0.45 * v) * 68.0
                               : v * 72.0 + 4.0 * sin(u * 10.0 + phase);
        return mix(baseColor, vec3(0.96, 0.72, 0.34), smoothstep(-0.3, 0.3, cos(bands + phase)));
    }
    if (info.y == 3u) {
        vec2 cell = floor(localUV * vec2(12.0, 8.0));
        return baseColor * (0.25 + 0.75 * mod(cell.x + cell.y, 2.0));
    }
    float diffuse = max(dot(normalize(worldNormal), normalize(light)), 0.0);
    return baseColor * (0.19 + 0.81 * diffuse);
}

bool inside(vec4 p) {
    return !any(isnan(p)) && !any(isinf(p)) && p.w > 0.0 &&
           all(greaterThanEqual(p.xy, vec2(-p.w))) && all(lessThan(p.xy, vec2(p.w))) &&
           p.z >= 0.0 && p.z <= p.w;
}

void main() {
    color = vec4(materialColor(), 1.0);
    objectID = info.x;
    motion = vec2(0.0);
    float status = 0.0; // No previous transform. Negative means outside the previous frustum.
    if (info.z != 0u) {
        status = -1.0;
        if (inside(previousClip) && inside(currentClip)) {
            // Both clips were perspective-correctly interpolated at this pixel center.
            motion = 0.5 * (previousClip.xy / previousClip.w - currentClip.xy / currentClip.w);
            status = 1.0;
        }
    }
    normalStatus = vec4(normalize(localNormal), status);
}

#version 450
#extension GL_GOOGLE_include_directive : require
#include "output.glsl"

layout(set = 0, binding = 0) uniform sampler2D colorMap;
layout(set = 0, binding = 1) uniform sampler2D normalMap;
layout(set = 0, binding = 2) uniform sampler2D motionMap;
layout(set = 0, binding = 3) uniform usampler2D idMap;
layout(set = 0, binding = 4) uniform sampler2D depthMap;
layout(set = 0, binding = 5) uniform sampler2D processedMap;
layout(push_constant) uniform Display { uint view; } display;
layout(location = 0) out vec4 outColor;

vec3 inspectPixel(ivec2 p) {
    if (display.view == 0u) return texelFetch(colorMap, p, 0).rgb;
    if (display.view == 6u || display.view == 17u) return texelFetch(processedMap, p, 0).rgb;
    uint id = texelFetch(idMap, p, 0).r;
    if (id == 0u) return vec3(0.0);
    if (display.view == 7u) {
        vec2 g = texelFetch(processedMap, p, 0).xy;
        return vec3(abs(g) * 3.0, 0.0);
    }
    if (display.view == 8u) {
        vec3 t = texelFetch(processedMap, p, 0).xyz;
        return sqrt(abs(t)) * 4.0;
    }
    if (display.view == 9u) {
        vec4 a = texelFetch(processedMap, p, 0);
        return vec3(a.xy * 0.5 + 0.5, a.w);
    }
    if (display.view == 10u) {
        float scale = float(textureSize(processedMap, 0).y) / 1080.0;
        return vec3(exp(texelFetch(processedMap, p, 0).z) / (8.0 * scale));
    }
    if (display.view == 11u) return vec3(texelFetch(processedMap, p, 0).w);
    if (display.view == 12u || display.view == 13u) return vec3(texelFetch(processedMap, p, 0).r);
    if (display.view == 14u) {
        vec2 xy = texelFetch(processedMap, p, 0).xy;
        return vec3(xy, sqrt(max(0.0, 1.0 - dot(xy, xy)))) * 0.5 + 0.5;
    }
    if (display.view == 15u) return vec3(texelFetch(processedMap, p, 0).z);
    if (display.view == 16u) return vec3(texelFetch(processedMap, p, 0).w);
    if (display.view == 1u) return texelFetch(normalMap, p, 0).xyz * 0.5 + 0.5;
    if (display.view == 2u) {
        vec2 pixels = texelFetch(motionMap, p, 0).rg * vec2(textureSize(motionMap, 0));
        return clamp(vec3(0.5 + pixels / 32.0, 0.5), 0.0, 1.0);
    }
    if (display.view == 3u) {
        return 0.47 + 0.43 * cos(float(id) * 2.4 + vec3(0, 2.1, 4.2));
    }
    if (display.view == 4u) {
        // Sequence cameras use a Vulkan ZO perspective with near=0.1 and far=100.
        float z = texelFetch(depthMap, p, 0).r;
        float distance = 10.0 / (100.0 - z * 99.9);
        return vec3(1.0 - smoothstep(1.0, 13.0, distance));
    }
    float status = texelFetch(normalMap, p, 0).w;
    if (status < 0.0) return vec3(0.86, 0.06, 0.04);
    if (status == 0.0) return vec3(1.0, 0.58, 0.04);
    return vec3(0.06, 0.68, 0.34);
}

void main() {
    outColor = displayColor(inspectPixel(ivec2(gl_FragCoord.xy)));
}

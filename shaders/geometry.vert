#version 450

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec2 uv;

// Mirrors ObjectData and SceneData in gfx/SceneUniforms.h.
struct ObjectData {
    mat4 model;
    mat4 previousModel;
    vec4 colorNoise;
    uvec4 info;
};
layout(std140, set = 0, binding = 0) uniform Scene {
    mat4 vp;
    mat4 previousVP;
    vec4 light;
    ObjectData objects[16];
} scene;
layout(push_constant) uniform Draw { uint index; } draw;

layout(location = 0) out vec4 currentClip;
layout(location = 1) out vec4 previousClip;
layout(location = 2) out vec3 localNormal;
layout(location = 3) out vec3 worldNormal;
layout(location = 4) out vec2 localUV;
layout(location = 5) flat out vec3 light;
layout(location = 6) flat out vec3 baseColor;
layout(location = 7) flat out uvec4 info;

void main() {
    ObjectData obj = scene.objects[draw.index];
    vec4 p = vec4(position, 1.0);
    currentClip = scene.vp * (obj.model * p);
    previousClip = scene.previousVP * (obj.previousModel * p);
    gl_Position = currentClip;
    localNormal = normal;
    worldNormal = transpose(inverse(mat3(obj.model))) * normal;
    localUV = uv;
    light = scene.light.xyz;
    baseColor = obj.colorNoise.rgb;
    info = obj.info;
}

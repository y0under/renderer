#version 450
#extension GL_GOOGLE_include_directive : require
#include "output.glsl"

layout(location = 0) in vec3 vNormal;
layout(location = 1) in vec2 vUV;

layout(location = 0) out vec4 outColor;

void main() {
  vec3 n = normalize(vNormal);
  outColor = displayColor(abs(n));
}

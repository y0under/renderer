// std140 layout shared with the CPU in OilPass.cc.
struct PaintObject {
    mat4 localFromClip;
    vec4 axisNoise;
    uvec4 info;
};
layout(std140, binding = PARAMS_BINDING) uniform PaintParams {
    vec4 brush;
    vec4 thresholds;
    vec4 light;
    vec4 shading;
    uvec4 frame;
    PaintObject objects[16];
} params;

uint objectIndex(uint id) {
    for (uint i = 0u; i < params.frame.y; ++i) {
        if (params.objects[i].info.x == id) return i;
    }
    return 0u;
}

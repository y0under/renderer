// sRGB swapchain attachments encode on write. Only UNORM needs this transfer.
layout(constant_id = 0) const bool manualSRGB = false;

vec4 displayColor(vec3 linear) {
    if (!manualSRGB) return vec4(linear, 1.0);
    vec3 c = clamp(linear, 0.0, 1.0);
    vec3 rgb = mix(1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, 12.92 * c,
                   lessThanEqual(c, vec3(0.0031308)));
    return vec4(rgb, 1.0);
}

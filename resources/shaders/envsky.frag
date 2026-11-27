#version 450
#extension GL_GOOGLE_include_directive : require

// Draws a made-up sky into one face of the sky cube. Must give the same light as skyRadiance in internal/engine/SkyModel.cpp (a test draws it and
// compares).
#include "cube.glsl"

layout(push_constant) uniform Push {
    vec4 zenith;      // rgb
    vec4 horizon;     // rgb
    vec4 ground;      // rgb
    vec4 sunGlow;     // rgb: colour of the glow, w: how bright it is (0: none)
    vec4 towardsSun;  // xyz: the direction to the sun, length 1 (or 0 for none), w: multiplies everything
    uvec4 face;       // x: which face of the cube is drawn
} push;

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outColor;

void main() {
    vec3 direction = cubeDirection(push.face.x, uv);
    float up = clamp(direction.y, -1.0, 1.0);
    float t = sqrt(abs(up));
    vec3 color = up >= 0.0 ? mix(push.horizon.rgb, push.zenith.rgb, t) : mix(push.horizon.rgb, push.ground.rgb, t);
    if (push.sunGlow.w > 0.0) {
        float alignment = max(dot(direction, push.towardsSun.xyz), 0.0);
        color += push.sunGlow.rgb * (pow(alignment, 8.0) * push.sunGlow.w);
    }
    outColor = vec4(color * push.towardsSun.w, 1.0);
}

#version 450
#extension GL_GOOGLE_include_directive : require

// The last step of drawing the scene: takes the HDR image the scene was drawn into, applies the exposure and a tone curve, and writes what the
// screen shows. The target is an sRGB image, so it converts these linear values to sRGB itself when it stores them.
#include "tonemap.glsl"

layout(set = 0, binding = 0) uniform sampler2D hdrScene;

layout(push_constant) uniform Push {
    float exposure; // a factor on the light (2 to the power of the exposure in stops)
    uint mapper;    // TONE_ACES, TONE_REINHARD, ...
} push;

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outColor;

void main() {
    vec3 light = texture(hdrScene, uv).rgb * push.exposure;
    outColor = vec4(toneMap(light, push.mapper), 1.0);
}

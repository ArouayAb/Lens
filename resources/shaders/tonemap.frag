#version 450
#extension GL_GOOGLE_include_directive : require

// The last step of drawing the scene: takes the HDR image the scene was drawn into, applies the exposure and a tone curve, and writes what the
// screen shows. The target is an sRGB image, so it converts these linear values to sRGB itself when it stores them.
#include "tonemap.glsl"

layout(set = 0, binding = 0) uniform sampler2D hdrScene;
layout(set = 0, binding = 2) uniform sampler2D reflectionImage; // light reflected from the picture itself, already weighted (the scene image when there are none: it is multiplied by 0)
layout(set = 0, binding = 1) uniform sampler2D bloomImage; // the light that glows, half the size (the scene image itself when there is no bloom: it is multiplied by 0)

layout(push_constant) uniform Push {
    float exposure; // a factor on the light (2 to the power of the exposure in stops)
    uint mapper;    // TONE_ACES, TONE_REINHARD, ...
    float bloom;    // how much of the glow is added to the scene (0: none)
    float reflections; // 1 to add the reflections, 0 not
} push;

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outColor;

void main() {
    // The glow is light like any other: added before the exposure and the curve.
    vec3 light = (texture(hdrScene, uv).rgb + texture(bloomImage, uv).rgb * push.bloom + texture(reflectionImage, uv).rgb * push.reflections) * push.exposure;
    outColor = vec4(toneMap(light, push.mapper), 1.0);
}

#version 450
#extension GL_GOOGLE_include_directive : require

// The frame thumbnail: one pixel of this small image is the mean colour of a cell of the scene as the tone mapping shows it (the exposure and the curve, without the glow, the reflections, the grade
// and the vignette). Each cell takes TAPS x TAPS samples of the scene image, so a thin bright thing is not missed between the samples of a single lookup. Written as sRGB 8-bit values.
#include "tonemap.glsl"

layout(set = 0, binding = 0) uniform sampler2D hdrScene;

layout(push_constant) uniform Push {
    float exposure; // a factor on the light (2 to the power of the exposure in stops)
    uint mapper;    // TONE_ACES, TONE_REINHARD, ...
    vec2 cell;      // the size of a cell in texture coordinates
} push;

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outColor;

const int TAPS = 4;

vec3 linearToSrgb(vec3 linear) {
    return mix(linear * 12.92, 1.055 * pow(linear, vec3(1.0 / 2.4)) - 0.055, step(0.0031308, linear));
}

void main() {
    vec3 sum = vec3(0.0);
    for (int y = 0; y < TAPS; ++y) {
        for (int x = 0; x < TAPS; ++x) {
            vec2 offset = (vec2(float(x), float(y)) + 0.5) / float(TAPS) - 0.5;
            vec3 light = texture(hdrScene, uv + offset * push.cell).rgb * push.exposure;
            sum += clamp(toneMap(light, push.mapper), 0.0, 1.0);
        }
    }
    outColor = vec4(linearToSrgb(sum / float(TAPS * TAPS)), 1.0);
}

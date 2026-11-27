#version 450

// One step down the bloom chain: reads an image and writes one of half the size, the average of the light around each pixel (13 taps, a wide soft filter, so that a bright point does not flicker as
// it moves). The first step also keeps only the light that is brighter than the threshold, with a soft knee, so that only what is brighter than "white" glows.

layout(set = 0, binding = 0) uniform sampler2D source;

layout(push_constant) uniform Push {
    float threshold; // light below this does not glow
    float knee;      // how wide the soft edge of the threshold is
    uint first;      // 1 for the first step, which applies the threshold
    float unused;
} push;

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outColor;

// What of a pixel's light glows: nothing below threshold - knee, all above threshold + knee, and a smooth curve between.
vec3 glow(vec3 color) {
    float brightness = max(color.r, max(color.g, color.b));
    float soft = clamp(brightness - push.threshold + push.knee, 0.0, 2.0 * push.knee);
    soft = soft * soft / (4.0 * push.knee + 1e-4);
    float contribution = max(soft, brightness - push.threshold) / max(brightness, 1e-4);
    return color * contribution;
}

vec3 fetch(vec2 at) {
    vec3 color = texture(source, at).rgb;
    return push.first == 1u ? glow(color) : color;
}

void main() {
    vec2 texel = 1.0 / vec2(textureSize(source, 0));
    // Thirteen taps: the middle, the eight around it two pixels away (in a square) and the four between, one pixel away.
    vec3 a = fetch(uv + texel * vec2(-2.0, 2.0));
    vec3 b = fetch(uv + texel * vec2(0.0, 2.0));
    vec3 c = fetch(uv + texel * vec2(2.0, 2.0));
    vec3 d = fetch(uv + texel * vec2(-2.0, 0.0));
    vec3 e = fetch(uv);
    vec3 f = fetch(uv + texel * vec2(2.0, 0.0));
    vec3 g = fetch(uv + texel * vec2(-2.0, -2.0));
    vec3 h = fetch(uv + texel * vec2(0.0, -2.0));
    vec3 i = fetch(uv + texel * vec2(2.0, -2.0));
    vec3 j = fetch(uv + texel * vec2(-1.0, 1.0));
    vec3 k = fetch(uv + texel * vec2(1.0, 1.0));
    vec3 l = fetch(uv + texel * vec2(-1.0, -1.0));
    vec3 m = fetch(uv + texel * vec2(1.0, -1.0));
    // The weights add up to 1: the middle and the four inner taps have an eighth each, the edges a sixteenth, the corners a thirty-second.
    vec3 light = e * 0.125 + (j + k + l + m) * 0.125 + (b + d + f + h) * 0.0625 + (a + c + g + i) * 0.03125;
    outColor = vec4(light, 1.0);
}

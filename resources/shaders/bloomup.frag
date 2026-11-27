#version 450

// One step up the bloom chain: the smaller (blurrier) image, spread with a tent filter over 3 by 3 of its pixels, added to the image of this size from the way down. What is added at every step is
// blurrier than the one before, so the glow has a bright core and a wide soft halo.

layout(set = 0, binding = 0) uniform sampler2D smaller; // the result of the step before, half the size
layout(set = 0, binding = 1) uniform sampler2D same;    // the image of this size from the way down

layout(push_constant) uniform Push {
    float radius; // how far the tent reaches, in pixels of the smaller image (1 is the usual)
    float unused0;
    float unused1;
    float unused2;
} push;

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outColor;

void main() {
    vec2 texel = push.radius / vec2(textureSize(smaller, 0));
    vec3 tent = texture(smaller, uv + texel * vec2(-1.0, 1.0)).rgb * 1.0 + texture(smaller, uv + texel * vec2(0.0, 1.0)).rgb * 2.0 + texture(smaller, uv + texel * vec2(1.0, 1.0)).rgb * 1.0
              + texture(smaller, uv + texel * vec2(-1.0, 0.0)).rgb * 2.0 + texture(smaller, uv).rgb * 4.0 + texture(smaller, uv + texel * vec2(1.0, 0.0)).rgb * 2.0
              + texture(smaller, uv + texel * vec2(-1.0, -1.0)).rgb * 1.0 + texture(smaller, uv + texel * vec2(0.0, -1.0)).rgb * 2.0 + texture(smaller, uv + texel * vec2(1.0, -1.0)).rgb * 1.0;
    outColor = vec4(tent / 16.0 + texture(same, uv).rgb, 1.0);
}

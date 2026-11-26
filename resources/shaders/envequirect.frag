#version 450
#extension GL_GOOGLE_include_directive : require

// Draws a picture of the whole sky (equirectangular: longitude across, latitude down) into one face of the sky cube. The picture is kept as RGBE,
// four bytes a pixel: three colours and an exponent they share, the way a Radiance .hdr file keeps light. It is read without blending, and the
// four nearest pixels are blended here, after they were turned back into light.
#include "cube.glsl"

layout(set = 0, binding = 0) uniform sampler2D picture;

layout(push_constant) uniform Push {
    vec4 intensity; // x: multiplies the light
    uvec4 face;     // x: which face of the cube is drawn
} push;

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outColor;

const float PI = 3.14159265359;

vec3 decode(vec4 texel) {
    return texel.rgb * 255.0 * exp2(texel.a * 255.0 - 136.0); // mantissa * 2 ^ (exponent - 128), the mantissa being a byte over 256
}

void main() {
    vec3 direction = cubeDirection(push.face.x, uv);
    float longitude = atan(direction.z, direction.x);
    float latitude = asin(clamp(direction.y, -1.0, 1.0));
    vec2 coordinate = vec2(0.5 + longitude / (2.0 * PI), 0.5 - latitude / PI);

    // Blend the four pixels around the point, as a linear filter would, but on light.
    ivec2 size = textureSize(picture, 0);
    vec2 at = coordinate * vec2(size) - 0.5;
    ivec2 base = ivec2(floor(at));
    vec2 fraction = at - vec2(base);
    vec3 light = vec3(0.0);
    for (int y = 0; y < 2; ++y) {
        for (int x = 0; x < 2; ++x) {
            ivec2 pixel = ivec2((base.x + x + size.x) % size.x, clamp(base.y + y, 0, size.y - 1)); // wraps around the sky, stops at the poles
            float weight = (x == 0 ? 1.0 - fraction.x : fraction.x) * (y == 0 ? 1.0 - fraction.y : fraction.y);
            light += decode(texelFetch(picture, pixel, 0)) * weight;
        }
    }
    outColor = vec4(light * push.intensity.x, 1.0);
}

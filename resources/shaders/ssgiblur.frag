#version 450
#extension GL_GOOGLE_include_directive : require

// Global illumination in screen space, the last step: a 5 by 5 average of the filtered light that does not cross the edge of a surface (a neighbour counts as much as its distance in front of the
// camera and the way it faces are those of this pixel). What is left of the noise is smoothed here; the scene's shader reads the result, with a linear read, for the pixels of the whole picture.
#include "octahedral.glsl"

layout(set = 0, binding = 0) uniform sampler2D light;
layout(set = 0, binding = 1) uniform sampler2D normalDepth;

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outLight;

void main() {
    vec4 here = texture(normalDepth, uv);
    if (here.w <= 0.0) {
        outLight = vec4(0.0);
        return;
    }
    vec3 normal = octahedralDecode(here.xy);
    vec2 texel = 1.0 / vec2(textureSize(light, 0));
    vec4 sum = vec4(0.0); // the light and the share of the rays that met a surface
    float weight = 0.0;
    for (int y = -2; y <= 2; ++y) {
        for (int x = -2; x <= 2; ++x) {
            vec2 at = uv + vec2(x, y) * texel;
            vec4 other = texture(normalDepth, at);
            if (other.w <= 0.0) continue;
            float depthWeight = exp(-abs(other.w - here.w) / (0.05 * here.w + 0.02));
            float normalWeight = pow(max(dot(octahedralDecode(other.xy), normal), 0.0), 8.0);
            float w = depthWeight * normalWeight;
            sum += texture(light, at) * w;
            weight += w;
        }
    }
    outLight = weight > 0.0 ? sum / weight : texture(light, uv);
}

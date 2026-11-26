#version 450
#extension GL_GOOGLE_include_directive : require

// Blurs the sky for one roughness, into one face of one level of the blurred cube. A rough surface reflects the light of a wide part of the sky, so
// the level for roughness r holds, for every direction, the light that a surface of that roughness facing it would reflect: an average of the sky
// around the direction, weighted the way the surface's tiny mirrors (GGX) send light back. The average is taken with a fixed set of well spread
// directions (importance sampling), and the very brightest light is cut so that a single bright spot does not make the whole level speckled.
#include "cube.glsl"

layout(set = 0, binding = 0) uniform samplerCube sky;

layout(push_constant) uniform Push {
    vec4 roughness; // x
    uvec4 face;     // x: which face of the cube is drawn
} push;

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outColor;

const float PI = 3.14159265359;
const uint SAMPLES = 128u;

// A well spread point in the unit square for the number i of n (Hammersley).
vec2 hammersley(uint i, uint n) {
    uint bits = (i << 16u) | (i >> 16u);
    bits = ((bits & 0x55555555u) << 1u) | ((bits & 0xAAAAAAAAu) >> 1u);
    bits = ((bits & 0x33333333u) << 2u) | ((bits & 0xCCCCCCCCu) >> 2u);
    bits = ((bits & 0x0F0F0F0Fu) << 4u) | ((bits & 0xF0F0F0F0u) >> 4u);
    bits = ((bits & 0x00FF00FFu) << 8u) | ((bits & 0xFF00FF00u) >> 8u);
    return vec2(float(i) / float(n), float(bits) * 2.3283064365386963e-10);
}

// A direction half-way between the view and the light, as a surface of this roughness makes them, around the normal n.
vec3 importanceSampleGgx(vec2 xi, vec3 n, float roughness) {
    float alpha = roughness * roughness;
    float phi = 2.0 * PI * xi.x;
    float cosTheta = sqrt((1.0 - xi.y) / (1.0 + (alpha * alpha - 1.0) * xi.y));
    float sinTheta = sqrt(1.0 - cosTheta * cosTheta);
    vec3 h = vec3(cos(phi) * sinTheta, sin(phi) * sinTheta, cosTheta);
    vec3 up = abs(n.z) < 0.999 ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
    vec3 tangent = normalize(cross(up, n));
    vec3 bitangent = cross(n, tangent);
    return normalize(tangent * h.x + bitangent * h.y + n * h.z);
}

void main() {
    vec3 n = cubeDirection(push.face.x, uv);
    float roughness = push.roughness.x;
    if (roughness < 0.001) {
        outColor = vec4(textureLod(sky, n, 0.0).rgb, 1.0); // a mirror: the sky as it is
        return;
    }
    vec3 v = n; // a surface seen straight on: the reflection of the view is the normal
    vec3 sum = vec3(0.0);
    float weight = 0.0;
    for (uint i = 0u; i < SAMPLES; ++i) {
        vec3 h = importanceSampleGgx(hammersley(i, SAMPLES), n, roughness);
        vec3 l = normalize(2.0 * dot(v, h) * h - v);
        float nDotL = dot(n, l);
        if (nDotL > 0.0) {
            sum += min(textureLod(sky, l, 0.0).rgb, vec3(64.0)) * nDotL;
            weight += nDotL;
        }
    }
    outColor = vec4(sum / max(weight, 0.0001), 1.0);
}

#version 450

// Ambient occlusion in screen space: how much of the sky above a point is hidden by what is near it. Sixteen points in a half sphere above the point (turned a little differently in every pixel of a
// 4 by 4 block, which the blur that follows takes out exactly) are looked up in the depth of the picture: a point that is behind something that is nearer to the camera is hidden. 1 is open, less is
// in a crease or a corner.

#extension GL_GOOGLE_include_directive : require
#include "octahedral.glsl"

layout(set = 0, binding = 0) uniform sampler2D normalDepth; // xy: the normal in camera space (octahedral), z: the reflectivity, w: the distance in front of the camera (0: nothing)

layout(push_constant) uniform Push {
    float projX;     // the projection's [0][0] and [1][1] (the second is negative: clip y points down in Vulkan)
    float projY;
    float radius;    // how far from a point, in metres, things can hide it
    float intensity; // the occlusion to the power of this: more is darker
} push;

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outOcclusion;

const int SAMPLES = 16;

void main() {
    vec4 here = texture(normalDepth, uv);
    if (here.w <= 0.0) {
        outOcclusion = vec4(1.0); // nothing drawn here
        return;
    }
    vec3 normal = octahedralDecode(here.xy);
    vec2 ndc = uv * 2.0 - 1.0;
    vec3 position = vec3(ndc.x * here.w / push.projX, ndc.y * here.w / push.projY, -here.w);

    ivec2 cell = ivec2(gl_FragCoord.xy) & 3;
    float turn = float(cell.x * 4 + cell.y) * (6.2831853 / 16.0);
    vec3 spin = vec3(cos(turn), sin(turn), 0.0);
    vec3 tangent = normalize(spin - normal * dot(spin, normal));
    vec3 bitangent = cross(normal, tangent);

    float hidden = 0.0;
    for (int i = 0; i < SAMPLES; ++i) {
        float height = (float(i) + 0.5) / float(SAMPLES);
        float ring = sqrt(1.0 - height * height);
        float around = float(i) * 2.39996323; // the golden angle: the points do not line up
        vec3 direction = tangent * (ring * cos(around)) + bitangent * (ring * sin(around)) + normal * height;
        float s = float(i + 1) / float(SAMPLES);
        vec3 point = position + direction * (mix(0.1, 1.0, s * s) * push.radius); // more of them close to the point
        float depth = -point.z;
        if (depth <= 0.0) continue;
        vec2 seen = vec2(push.projX * point.x, push.projY * point.y) / depth * 0.5 + 0.5;
        if (any(lessThan(seen, vec2(0.0))) || any(greaterThan(seen, vec2(1.0)))) continue;
        float surface = texture(normalDepth, seen).w;
        if (surface <= 0.0) continue; // nothing there: open sky
        // Hidden if the picture has something nearer than the point; but something far nearer than the point's own surface (a pole in front of it) is no occluder of it.
        float reach = smoothstep(0.0, 1.0, push.radius / abs(here.w - surface));
        if (surface < depth - (0.02 + 0.01 * depth)) hidden += reach; // the bias grows with distance: far floor, seen at a slant, is not its own occluder
    }
    float open = clamp(1.0 - hidden / float(SAMPLES), 0.0, 1.0);
    outOcclusion = vec4(vec3(pow(open, push.intensity)), 1.0);
}

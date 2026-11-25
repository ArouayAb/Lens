#version 450
#extension GL_GOOGLE_include_directive : require

// Per-frame data (set 0): camera and lights.
#include "frame.glsl"

// Per-object data, sent with each draw call. Must match MeshPushConstants.
layout(push_constant) uniform Push {
    mat4 model;
} push;

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUv;
layout(location = 3) in vec4 inTangent; // xyz: direction of the texture's u axis, w: +1 or -1 if the texture is mirrored

layout(location = 0) out vec3 worldNormal;
layout(location = 1) out vec2 uv;
layout(location = 2) out vec3 worldPosition;
layout(location = 3) out vec4 worldTangent;

void main() {
    // Model space -> world space -> camera space -> clip space.
    vec4 world = push.model * vec4(inPosition, 1.0);
    gl_Position = frame.projection * frame.view * world;
    worldPosition = world.xyz; // the point lights need to know where this point is
    // Correct for objects that are only rotated, translated or uniformly scaled.
    worldNormal = mat3(push.model) * inNormal;
    worldTangent = vec4(mat3(push.model) * inTangent.xyz, inTangent.w);
    uv = inUv;
}

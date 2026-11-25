#version 450

// Per-frame data (set 0): camera and light. Must match FrameUniforms in MeshPipeline.hpp.
layout(set = 0, binding = 0) uniform FrameData {
    mat4 view;
    mat4 projection;
    vec4 lightDirection;
} frame;

// Per-object data, sent with each draw call. Must match MeshPushConstants.
layout(push_constant) uniform Push {
    mat4 model;
} push;

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUv;

layout(location = 0) out vec3 worldNormal;
layout(location = 1) out vec2 uv;

void main() {
    // Model space -> world space -> camera space -> clip space.
    gl_Position = frame.projection * frame.view * push.model * vec4(inPosition, 1.0);
    // Correct for objects that are only rotated, translated or uniformly scaled.
    worldNormal = mat3(push.model) * inNormal;
    uv = inUv;
}

#version 450
#extension GL_GOOGLE_include_directive : require

// Per-frame data (set 0): camera and lights.
#include "frame.glsl"

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUv;
layout(location = 3) in vec4 inTangent; // xyz: direction of the texture's u axis, w: +1 or -1 if the texture is mirrored

// Per-instance data (a second vertex buffer, advancing once for each instance of a draw): the object's model matrix, as its four columns. Must match the instance layout of the mesh
// pipelines (ScenePass). Four vec4s and not a mat4, so that each is one location of four numbers.
layout(location = 4) in vec4 inModel0;
layout(location = 5) in vec4 inModel1;
layout(location = 6) in vec4 inModel2;
layout(location = 7) in vec4 inModel3;
layout(location = 8) in vec4 inFade; // x: the fade of the cross-fade between two levels of detail (see lodfade.glsl)

layout(location = 0) out vec3 worldNormal;
layout(location = 1) out vec2 uv;
layout(location = 2) out vec3 worldPosition;
layout(location = 3) out vec4 worldTangent;
layout(location = 4) out flat float fade;

void main() {
    mat4 model = mat4(inModel0, inModel1, inModel2, inModel3);
    // Model space -> world space -> camera space -> clip space.
    vec4 world = model * vec4(inPosition, 1.0);
    gl_Position = frame.projection * frame.view * world;
    worldPosition = world.xyz; // the point lights need to know where this point is
    // Correct for objects that are only rotated, translated or uniformly scaled.
    worldNormal = mat3(model) * inNormal;
    worldTangent = vec4(mat3(model) * inTangent.xyz, inTangent.w);
    uv = inUv;
    fade = inFade.x;
}

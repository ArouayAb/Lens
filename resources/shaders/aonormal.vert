#version 450
#extension GL_GOOGLE_include_directive : require

// The depth and normals pass of the ambient occlusion: the opaque things again, with only their positions and normals, into a small image of one sample a pixel. Must match the instance layout
// of the mesh pipelines (the matrices at the inputs 4 to 7).
#include "frame.glsl"

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 4) in vec4 inModel0;
layout(location = 5) in vec4 inModel1;
layout(location = 6) in vec4 inModel2;
layout(location = 7) in vec4 inModel3;
layout(location = 8) in vec4 inFade; // the cross-fade between levels of detail (lodfade.glsl)

layout(location = 0) out vec3 viewNormal;
layout(location = 1) out float viewDepth;
layout(location = 2) out flat float fade;

void main() {
    fade = inFade.x;
    mat4 model = mat4(inModel0, inModel1, inModel2, inModel3);
    vec4 view = frame.view * (model * vec4(inPosition, 1.0));
    gl_Position = frame.projection * view;
    viewNormal = mat3(frame.view) * (mat3(model) * inNormal);
    viewDepth = -view.z; // how far in front of the camera
}

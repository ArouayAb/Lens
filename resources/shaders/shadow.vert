#version 450

// The shadow pass: only where each vertex of a mesh ends up as the light sees it. The matrix is the light's view and projection times the model matrix of the object, worked out on the CPU
// (so the depths are the same however the objects are drawn), and arrives as the per-instance data: its four columns, one set for each instance of a draw. This pass needs nothing else (no bind
// groups, no push constants).
layout(location = 0) in vec3 inPosition;

layout(location = 4) in vec4 inLightModel0;
layout(location = 5) in vec4 inLightModel1;
layout(location = 6) in vec4 inLightModel2;
layout(location = 7) in vec4 inLightModel3;

void main() {
    mat4 lightModel = mat4(inLightModel0, inLightModel1, inLightModel2, inLightModel3);
    gl_Position = lightModel * vec4(inPosition, 1.0);
}

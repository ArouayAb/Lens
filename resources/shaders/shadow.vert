#version 450

// The shadow pass: only where each vertex of a mesh ends up as the light sees it. The matrix is the light's view and projection times the model
// matrix of the object, worked out on the CPU, so this pass needs nothing else (no bind groups).
layout(push_constant) uniform Push {
    mat4 lightModel;
} push;

layout(location = 0) in vec3 inPosition;

void main() {
    gl_Position = push.lightModel * vec4(inPosition, 1.0);
}

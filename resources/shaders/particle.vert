#version 450
#extension GL_GOOGLE_include_directive : require

// A particle: a square that always faces the camera, made from the vertex number and one instance (where it is, how big, and its colour). No vertex buffer: six vertices make the two triangles.
#include "frame.glsl"
#include "fog.glsl"

layout(location = 0) in vec4 positionSize; // xyz: the centre in the world, w: the size across, in metres
layout(location = 1) in vec4 color;        // rgb: linear light, a: opacity

layout(location = 0) out vec2 corner;      // -1..1 across the square, for the round shape
layout(location = 1) out vec4 particleColor;
layout(location = 2) out float fogged;     // how much of the fog is between the camera and this particle: it fades into it

void main() {
    // The corners of the two triangles of a square.
    const vec2 corners[6] = vec2[6](vec2(-1.0, -1.0), vec2(1.0, -1.0), vec2(1.0, 1.0), vec2(-1.0, -1.0), vec2(1.0, 1.0), vec2(-1.0, 1.0));
    vec2 offset = corners[gl_VertexIndex];
    // The camera's right and up in the world: the first two rows of the view matrix's turn.
    vec3 right = vec3(frame.view[0][0], frame.view[1][0], frame.view[2][0]);
    vec3 up = vec3(frame.view[0][1], frame.view[1][1], frame.view[2][1]);
    vec3 world = positionSize.xyz + (right * offset.x + up * offset.y) * (positionSize.w * 0.5);
    gl_Position = frame.projection * frame.view * vec4(world, 1.0);
    corner = offset;
    particleColor = color;
    fogged = fogAmount(positionSize.xyz);
}

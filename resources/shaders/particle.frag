#version 450
#extension GL_GOOGLE_include_directive : require

// A particle's colour (see particleshade.glsl), drawn inside the scene pass.
#include "particleshade.glsl"

layout(location = 0) in vec2 corner;
layout(location = 1) in vec4 particleColor;
layout(location = 2) in float fogged;

layout(location = 0) out vec4 outColor;

void main() {
    outColor = particleShade(corner, particleColor, fogged);
}

#version 450
#extension GL_GOOGLE_include_directive : require

// A particle's colour (see particleshade.glsl), drawn over the finished picture of the temporal anti-aliasing. That image has no depth buffer, so a particle is tested against the depth image of the
// depth pass (the distance in front of the camera of what was drawn at each pixel): one that is behind it is hidden. The glass and the cut-outs are not in that image, as for the other effects that use it.
#include "particleshade.glsl"

layout(set = 1, binding = 0) uniform sampler2D normalDepth; // w: the distance in front of the camera (0: nothing)

layout(location = 0) in vec2 corner;
layout(location = 1) in vec4 particleColor;
layout(location = 2) in float fogged;
layout(location = 3) in float viewDepth;

layout(location = 0) out vec4 outColor;

void main() {
    float seen = texelFetch(normalDepth, ivec2(gl_FragCoord.xy), 0).w;
    if (seen > 0.0 && viewDepth > seen) discard; // behind what is drawn here
    outColor = particleShade(corner, particleColor, fogged);
}

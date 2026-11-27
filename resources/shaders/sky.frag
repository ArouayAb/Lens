#version 450
#extension GL_GOOGLE_include_directive : require

// The background of a scene that has an environment: the sky cube, seen in the direction each pixel looks. The direction is worked out by taking the
// pixel's place on the far plane back to the world with the inverse of the camera's matrices.
#include "frame.glsl"

layout(set = 0, binding = 3) uniform samplerCube environmentSky;

layout(location = 0) in vec2 ndc;
layout(location = 0) out vec4 outColor;

void main() {
    vec4 far = frame.inverseViewProjection * vec4(ndc, 1.0, 1.0);
    vec3 direction = normalize(far.xyz / far.w - frame.cameraPosition.xyz);
    outColor = vec4(textureLod(environmentSky, direction, 0.0).rgb * frame.environmentParams.z, 1.0);
}

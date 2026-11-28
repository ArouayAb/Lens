#version 450
#extension GL_GOOGLE_include_directive : require

// The depth image (aonormal.frag is the one without the velocity): the normal (in camera space, length 1) in two numbers, how much the surface reflects, and how far in front of the camera this point is. A distance of 0 is what the image is
// cleared to: nothing here. And the velocity image: where this point was in the last frame, as a step from where it is now, in picture units (0 to 1 across), so that `uv + velocity` finds it. Cleared to
// 0, which is where nothing is drawn.
#include "octahedral.glsl"
#include "lodfade.glsl"

layout(push_constant) uniform Push {
    float reflectivity; // 0 for a surface that does not reflect (rough, not metal), up to 1 (a mirror)
} push;

layout(location = 0) in vec3 viewNormal;
layout(location = 1) in float viewDepth;
layout(location = 2) in vec3 currentClip;
layout(location = 3) in vec3 previousClip;
layout(location = 4) in flat float fade;
layout(location = 0) out vec4 outNormalDepth; // xy: the normal, z: the reflectivity, w: the distance
layout(location = 1) out vec2 outVelocity;

void main() {
    if (!lodKeep(fade, gl_FragCoord.xy)) discard; // the other level of detail has this pixel: the same ones as in the scene
    vec3 normal = normalize(viewNormal);
    if (!gl_FrontFacing) normal = -normal; // the back of a double-sided surface faces the other way
    outNormalDepth = vec4(octahedralEncode(normal), push.reflectivity, viewDepth);
    // Clip space is two units across and the picture one. A point that was behind the camera in the last frame has no place there: it has no velocity.
    outVelocity = previousClip.z > 1.0e-4 ? (previousClip.xy / previousClip.z - currentClip.xy / currentClip.z) * 0.5 : vec2(0.0);
}

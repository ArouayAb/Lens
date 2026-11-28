#version 450
#extension GL_GOOGLE_include_directive : require

// The depth image: the normal (in camera space, length 1) in two numbers, how much the surface reflects, and how far in front of the camera this point is. A distance of 0 is what the image is
// cleared to: nothing here.
#include "octahedral.glsl"
#include "lodfade.glsl"

layout(push_constant) uniform Push {
    float reflectivity; // 0 for a surface that does not reflect (rough, not metal), up to 1 (a mirror)
} push;

layout(location = 0) in vec3 viewNormal;
layout(location = 1) in float viewDepth;
layout(location = 2) in flat float fade;
layout(location = 0) out vec4 outNormalDepth; // xy: the normal, z: the reflectivity, w: the distance

void main() {
    if (!lodKeep(fade, gl_FragCoord.xy)) discard; // the other level of detail has this pixel: the same ones as in the scene
    vec3 normal = normalize(viewNormal);
    if (!gl_FrontFacing) normal = -normal; // the back of a double-sided surface faces the other way
    outNormalDepth = vec4(octahedralEncode(normal), push.reflectivity, viewDepth);
}

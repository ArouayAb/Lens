#version 450
#extension GL_GOOGLE_include_directive : require

// A particle drawn over the picture that temporal anti-aliasing made, after it: the projection of the frame is shifted a fraction of a pixel (a different one each frame), and the blend of frames takes
// that out of the scene, but nothing would take it out of the particles, whose edges would shimmer. So here the shift is taken out of the position (the same way the velocity does it).
#include "particlevertex.glsl"

void main() {
    vec4 clip = particleVertex();
    gl_Position = vec4(clip.xy - frame.motionParams.xy * clip.w, clip.zw);
}

#version 450
#extension GL_GOOGLE_include_directive : require

// A particle drawn inside the scene pass, where the scene's own depth hides what is behind a wall.
#include "particlevertex.glsl"

void main() {
    gl_Position = particleVertex();
}

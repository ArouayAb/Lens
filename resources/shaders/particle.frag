#version 450

// A particle's colour: a round soft dot (opaque in the middle, fading to nothing at the edge of the square) in the particle's colour and opacity. The blend of the pipeline adds it to what is behind
// it or puts it over.

layout(location = 0) in vec2 corner;
layout(location = 1) in vec4 particleColor;
layout(location = 2) in float fogged;

layout(location = 0) out vec4 outColor;

void main() {
    float distance = length(corner);
    if (distance >= 1.0) discard;
    float soft = 1.0 - distance;
    outColor = vec4(particleColor.rgb, particleColor.a * soft * soft * (3.0 - 2.0 * soft) * (1.0 - fogged)); // and fades into the fog // a smooth fall from the middle to the edge
}

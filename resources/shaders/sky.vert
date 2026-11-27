#version 450

// The background: one triangle that covers the whole picture, at the far end of the depth range (just in front of it, so that the depth test, which
// only lets through what is nearer, lets the sky through everywhere that nothing was drawn). `ndc` is where in the picture a pixel is, -1 to 1.

layout(location = 0) out vec2 ndc;

void main() {
    vec2 corner = vec2(float((gl_VertexIndex << 1) & 2), float(gl_VertexIndex & 2));
    ndc = corner * 2.0 - 1.0;
    gl_Position = vec4(ndc, 0.9999999, 1.0);
}

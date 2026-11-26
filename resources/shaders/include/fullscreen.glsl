// The vertex shader of every pass that covers the whole picture: one triangle made from the vertex number alone (no vertex buffer). The corners are
// (-1,-1), (3,-1) and (-1,3), so it covers all of it and the rest is cut off. `uv` runs 0..1 over the picture, with (0, 0) at the top left.

layout(location = 0) out vec2 uv;

void main() {
    vec2 corner = vec2(float((gl_VertexIndex << 1) & 2), float(gl_VertexIndex & 2));
    uv = corner;
    gl_Position = vec4(corner * 2.0 - 1.0, 0.0, 1.0);
}

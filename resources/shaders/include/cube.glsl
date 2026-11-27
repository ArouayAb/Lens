// Cube maps: which way a pixel of a face of the cube looks. The six faces are +X, -X, +Y, -Y, +Z, -Z (0 to 5), and u and v run from -1 to 1 across a
// face (u to the right, v downwards, as the rows of the picture). This is the table of the graphics APIs for cube maps, so the faces drawn here are
// the ones a samplerCube reads.

vec3 cubeDirection(uint face, vec2 uv) {
    float u = uv.x * 2.0 - 1.0;
    float v = uv.y * 2.0 - 1.0;
    vec3 direction;
    if (face == 0u) direction = vec3(1.0, -v, -u);
    else if (face == 1u) direction = vec3(-1.0, -v, u);
    else if (face == 2u) direction = vec3(u, 1.0, v);
    else if (face == 3u) direction = vec3(u, -1.0, -v);
    else if (face == 4u) direction = vec3(u, -v, 1.0);
    else direction = vec3(-u, -v, -1.0);
    return normalize(direction);
}

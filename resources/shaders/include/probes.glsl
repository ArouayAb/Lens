// The light probes: a grid of "ambient cubes" (six colours a probe, one for each axis direction) that a baking pass filled by looking at the scene from each probe. Include after frame.glsl, and declare
// `sampler2D lightProbes` (set 0, binding 5) before. See internal/engine/ProbeMath.hpp for how the texels are laid out: probe (x, y, z), face f is the texel 6x + f of the row y + countY * z, kept
// as RGBE (three mantissas and a shared exponent) in bytes.

vec3 probeDecode(vec4 texel) {
    return texel.rgb * 255.0 * exp2(texel.a * 255.0 - 136.0); // mantissa * 2 ^ (exponent - 128), the mantissa being a byte over 256
}

// The light that probe (x, y, z) gives a surface that faces `normal`: the three faces of its cube that the normal faces, each by the square of that component of the normal.
vec3 probeLight(ivec3 probe, vec3 normal) {
    ivec3 counts = ivec3(frame.probeCounts.xyz + 0.5);
    vec2 size = vec2(float(6 * counts.x), float(counts.y * counts.z));
    float row = float(probe.y + counts.y * probe.z) + 0.5;
    int fx = normal.x < 0.0 ? 1 : 0;
    int fy = normal.y < 0.0 ? 3 : 2;
    int fz = normal.z < 0.0 ? 5 : 4;
    vec3 squared = normal * normal;
    vec3 light = probeDecode(texture(lightProbes, vec2((float(probe.x * 6 + fx) + 0.5) / size.x, row / size.y))) * squared.x;
    light += probeDecode(texture(lightProbes, vec2((float(probe.x * 6 + fy) + 0.5) / size.x, row / size.y))) * squared.y;
    light += probeDecode(texture(lightProbes, vec2((float(probe.x * 6 + fz) + 0.5) / size.x, row / size.y))) * squared.z;
    return light;
}

// The light the grid gives at a point of the world for a surface that faces `normal`, blended between the eight probes around the point, and how much of it to trust (`weight`: 1 inside the box, down to
// 0 one cell outside it, where the scene's own ambient light takes over again).
vec3 probeIndirect(vec3 world, vec3 normal, out float weight) {
    vec3 counts = frame.probeCounts.xyz;
    vec3 last = counts - 1.0;
    vec3 grid = (world - frame.probeMin.xyz) / frame.probeSize.xyz * last; // in cells, 0 at the first probe
    vec3 outside = max(max(-grid, grid - last), vec3(0.0));
    weight = 1.0 - clamp(max(outside.x, max(outside.y, outside.z)), 0.0, 1.0);
    if (weight <= 0.0) return vec3(0.0);
    vec3 inside = clamp(grid, vec3(0.0), last);
    vec3 base = min(floor(inside), last - 1.0);
    vec3 fraction = inside - base;
    ivec3 corner = ivec3(base);
    vec3 light = vec3(0.0);
    for (int i = 0; i < 8; ++i) {
        ivec3 offset = ivec3(i & 1, (i >> 1) & 1, (i >> 2) & 1);
        vec3 w3 = mix(vec3(1.0) - fraction, fraction, vec3(offset));
        light += probeLight(corner + offset, normal) * (w3.x * w3.y * w3.z);
    }
    return light;
}

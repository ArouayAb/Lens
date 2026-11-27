// The colour of a particle: a round soft dot (opaque in the middle, fading to nothing at the edge of the square) in the particle's colour and opacity, fading into the fog. The blend of the pipeline adds
// it to what is behind it or puts it over. `particleShade` discards what is outside the dot.
vec4 particleShade(vec2 corner, vec4 particleColor, float fogged) {
    float distance = length(corner);
    if (distance >= 1.0) discard;
    float soft = 1.0 - distance;
    return vec4(particleColor.rgb, particleColor.a * soft * soft * (3.0 - 2.0 * soft) * (1.0 - fogged)); // a smooth fall from the middle to the edge
}

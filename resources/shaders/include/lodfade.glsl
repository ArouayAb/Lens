// The cross-fade between two levels of detail of a mesh, by dithering: each of the two is drawn with a `fade`, and between them they take every pixel once. A fade of 1 is a plain draw.
// A positive fade keeps the pixels whose noise is under it (the level fading in, with the weight of the change); a negative one keeps the rest (the level fading out). The noise is the same
// for both, from the position on the screen, so no pixel is lost or drawn twice, and the pictures of the depth pass and the scene dither alike.

// Noise from 0 up to but not including 1, steady from frame to frame (the temporal anti-aliasing then averages the pattern into a soft change) and well spread over the screen.
float lodNoise(vec2 pixel) {
    return fract(52.9829189 * fract(dot(pixel, vec2(0.06711056, 0.00583715))));
}

bool lodKeep(float fade, vec2 pixel) {
    if (fade >= 1.0) return true;
    const float noise = lodNoise(pixel);
    return fade >= 0.0 ? noise < fade : noise >= -fade;
}

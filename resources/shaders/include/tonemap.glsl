// Tone mapping: squeezes light of any brightness (HDR, linear, 0 to infinity) into what a screen shows (0 to 1, still linear: the
// window's image converts to sRGB when it is stored). Every curve works on the three colour channels together or separately as noted.
// Must give the same results as internal/engine/ToneMapping.cpp (a test draws values through both and compares).

const uint TONE_ACES = 0u;     // ACES filmic curve (Narkowicz's fit): contrast, a soft shoulder, colours drift a little towards white
const uint TONE_REINHARD = 1u; // x / (1 + x): simple and soft, flat in the darks
const uint TONE_NEUTRAL = 2u;  // Khronos PBR Neutral: keeps base colours as they are, compresses only the brightest part
const uint TONE_LINEAR = 3u;   // no curve, just cut off at 1: what the engine did before HDR (for comparing)

vec3 toneMapAces(vec3 x) {
    x = max(x, vec3(0.0));
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

vec3 toneMapReinhard(vec3 x) {
    x = max(x, vec3(0.0));
    return x / (1.0 + x);
}

vec3 toneMapNeutral(vec3 color) {
    color = max(color, vec3(0.0));
    const float startCompression = 0.8 - 0.04;
    const float desaturation = 0.15;
    float x = min(color.r, min(color.g, color.b));
    float offset = x < 0.08 ? x - 6.25 * x * x : 0.04;
    color -= offset;
    float peak = max(color.r, max(color.g, color.b));
    if (peak < startCompression) return color;
    const float d = 1.0 - startCompression;
    float newPeak = 1.0 - d * d / (peak + d - startCompression);
    color *= newPeak / peak;
    float g = 1.0 - 1.0 / (desaturation * (peak - newPeak) + 1.0);
    return mix(color, newPeak * vec3(1.0), g);
}

vec3 toneMap(vec3 color, uint mapper) {
    if (mapper == TONE_ACES) return toneMapAces(color);
    if (mapper == TONE_REINHARD) return toneMapReinhard(color);
    if (mapper == TONE_NEUTRAL) return toneMapNeutral(color);
    return clamp(color, 0.0, 1.0);
}

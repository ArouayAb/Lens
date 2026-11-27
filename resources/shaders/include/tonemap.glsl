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

// The look after the curve (see ColorGrade in internal/engine/ToneMapping.hpp, which does the same in C++ so that it can be tested): warmth, saturation, contrast around the middle grey, cut to 0..1.
// A neutral number is skipped, so a picture with the neutral grade is exactly the picture without it.
const float GRADE_PIVOT = 0.18;

vec3 colorGrade(vec3 color, float contrast, float saturation, float warmth) {
    if (warmth != 0.0) color *= vec3(1.0 + 0.2 * warmth, 1.0, 1.0 - 0.2 * warmth);
    if (saturation != 1.0) {
        float luma = dot(color, vec3(0.2126, 0.7152, 0.0722));
        color = max(vec3(luma) + (color - vec3(luma)) * saturation, vec3(0.0));
    }
    if (contrast != 1.0) color = GRADE_PIVOT * pow(max(color, vec3(1e-4)) / GRADE_PIVOT, vec3(contrast));
    return clamp(color, 0.0, 1.0);
}

// How much of the light is left at a place of the picture: 1 in the middle, down to 1 - intensity at the corners; it starts at `radius` of the way from the middle to the corner.
float vignetteFactor(vec2 uv, float intensity, float radius) {
    if (intensity <= 0.0) return 1.0;
    float distance = length(uv * 2.0 - 1.0) / 1.41421356;
    float t = clamp((distance - radius) / max(1.0 - radius, 1e-4), 0.0, 1.0);
    return 1.0 - intensity * (t * t * (3.0 - 2.0 * t));
}

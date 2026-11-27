#version 450

// Depth of field: each pixel is the average of the light in a disc around it, as wide as the pixel is out of focus. How wide that is comes from the distance in front of the camera, which the depth image
// holds: nothing at the focus, more the farther from it as a share of the distance (a thing far behind the focus is blurred about as much as the lens can). Sixteen points on the disc, turned a
// different way in each pixel (so the grain is fine and not bands). A sample that is nearer to the camera than the pixel only counts for as much as it is itself blurred enough to reach it: a sharp
// thing in front does not smear into the blur behind it. Nothing drawn (the sky) counts as very far.

layout(set = 0, binding = 0) uniform sampler2D sceneColor;
layout(set = 0, binding = 1) uniform sampler2D normalDepth; // w: the distance in front of the camera (0: nothing)

layout(push_constant) uniform Push {
    float focus;    // the distance in focus, in metres
    float strength; // pixels of blur for a point at the greatest distance (the lens: the picture's height over the f-number)
    float maxBlur;  // the most, in pixels
    float unused;
} push;

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outColor;

const int TAPS = 16;
const float FAR = 10000.0;

// How blurred a point at this distance is, as the radius of a disc in pixels.
float blurAt(float depth) {
    float d = depth > 0.0 ? depth : FAR;
    return clamp(push.strength * abs(d - push.focus) / d, 0.0, push.maxBlur);
}

void main() {
    float centreDepth = texture(normalDepth, uv).w;
    float centreBlur = blurAt(centreDepth);
    vec3 centre = texture(sceneColor, uv).rgb;
    if (centreBlur < 0.5) {
        outColor = vec4(centre, 1.0); // in focus: as it is
        return;
    }
    vec2 texel = 1.0 / vec2(textureSize(sceneColor, 0));
    float noise = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) * 6.2831853;
    vec3 sum = centre;
    float weight = 1.0;
    for (int i = 0; i < TAPS; ++i) {
        float radius = centreBlur * sqrt((float(i) + 0.5) / float(TAPS));
        float angle = float(i) * 2.39996323 + noise;
        vec2 at = uv + vec2(cos(angle), sin(angle)) * radius * texel;
        float depth = texture(normalDepth, at).w;
        float own = blurAt(depth);
        float sampleDepth = depth > 0.0 ? depth : FAR;
        float centreFar = centreDepth > 0.0 ? centreDepth : FAR;
        // Behind or level with the pixel: it counts. In front of it: only as much as its own blur reaches this far.
        float w = sampleDepth >= centreFar ? 1.0 : clamp(own / max(radius, 1.0), 0.0, 1.0);
        sum += texture(sceneColor, at).rgb * w;
        weight += w;
    }
    outColor = vec4(sum / weight, 1.0);
}

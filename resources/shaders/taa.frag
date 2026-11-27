#version 450

// Temporal anti-aliasing. This frame was drawn shifted by a fraction of a pixel (a different one every frame), so each frame saw the edges a little differently. Where each pixel was in the last frame is
// worked out from its distance in front of the camera (the depth image) and how the camera moved, and the last frame's result (the history) is read there and blended with this frame's colour: the blend
// of many frames is the smooth edge. Two things keep it from smearing. The history is first brought inside the range of colours that this frame has around the pixel (3 by 3): what is not in that range
// is what was there before something moved, and is not trusted. And where the last frame's place is off the picture there is no history. The blend is made in a compressed range (colour over one plus its
// brightest channel), so one very bright pixel does not glitter. Only the camera's movement is followed, not the objects': an object that moves leaves a little of its old place, held in by the range.

layout(set = 0, binding = 0) uniform sampler2D sceneColor;
layout(set = 0, binding = 1) uniform sampler2D normalDepth; // w: the distance in front of the camera (0: nothing)
layout(set = 0, binding = 2) uniform sampler2D history;

layout(push_constant) uniform Push {
    mat4 reproject;  // a point in this frame's camera space -> the last frame's clip space
    float projX;     // the projection's [0][0] and [1][1] (the second is negative)
    float projY;
    float keep;      // how much of the history stays (0: none, for the first frame and after a change of size)
    float unused;
} push;

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outColor;

const float FAR = 1000.0; // what nothing drawn (the sky) is taken to be: far enough that only the camera's turning moves it

vec3 compress(vec3 c) {
    return c / (1.0 + max(max(c.r, c.g), c.b));
}

vec3 expand(vec3 c) {
    return c / (1.0 - min(max(max(c.r, c.g), c.b), 0.9999));
}

void main() {
    vec2 texel = 1.0 / vec2(textureSize(sceneColor, 0));
    vec3 now = compress(texture(sceneColor, uv).rgb);
    if (push.keep <= 0.0) {
        outColor = vec4(expand(now), 1.0);
        return;
    }

    vec3 low = now;
    vec3 high = now;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            vec3 around = compress(texture(sceneColor, uv + vec2(x, y) * texel).rgb);
            low = min(low, around);
            high = max(high, around);
        }
    }

    float depth = texture(normalDepth, uv).w;
    float d = depth > 0.0 ? depth : FAR;
    vec2 ndc = uv * 2.0 - 1.0;
    vec4 before = push.reproject * vec4(ndc.x * d / push.projX, ndc.y * d / push.projY, -d, 1.0);
    vec2 beforeUv = before.xy / before.w * 0.5 + 0.5;
    bool inside = before.w > 0.0 && all(greaterThanEqual(beforeUv, vec2(0.0))) && all(lessThanEqual(beforeUv, vec2(1.0)));
    if (!inside) {
        outColor = vec4(expand(now), 1.0);
        return;
    }

    vec3 old = clamp(compress(texture(history, beforeUv).rgb), low, high);
    outColor = vec4(expand(mix(now, old, push.keep)), 1.0);
}

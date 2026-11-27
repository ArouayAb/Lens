#version 450
#extension GL_GOOGLE_include_directive : require

// Temporal anti-aliasing. This frame was drawn shifted by a fraction of a pixel (a different one every frame), so each frame saw the edges a little differently. Where each pixel was in the last frame is
// in the velocity image (the things that were drawn: motion.glsl), or follows from how the camera moved (the sky), and the last frame's result (the history) is read there and blended with this frame's
// colour: the blend of many frames is the smooth edge. Two things keep it from smearing. The history is first brought inside the range of colours that this frame has around the pixel (3 by 3): what is not in that range
// is what was there before something moved, and is not trusted. And where the last frame's place is off the picture there is no history. The blend is made in a compressed range (colour over one plus its
// brightest channel), so one very bright pixel does not glitter.
#include "motion.glsl"

layout(set = 0, binding = 0) uniform sampler2D sceneColor;
layout(set = 0, binding = 1) uniform sampler2D normalDepth; // w: the distance in front of the camera (0: nothing)
layout(set = 0, binding = 2) uniform sampler2D history;
layout(set = 0, binding = 3) uniform sampler2D velocityImage; // where each point of what was drawn was in the last frame, as a step from where it is now

layout(push_constant) uniform Push {
    mat4 reproject;  // a point in this frame's camera space -> the last frame's clip space (for what the velocity image has nothing of)
    float projX;     // the projection's [0][0] and [1][1] (the second is negative)
    float projY;
    float keep;      // how much of the history stays (0: none, for the first frame and after a change of size)
    float unused;
} push;

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outColor;

vec3 compress(vec3 c) {
    return c / (1.0 + max(max(c.r, c.g), c.b));
}

vec3 expand(vec3 c) {
    return c / (1.0 - min(max(max(c.r, c.g), c.b), 0.9999));
}

// The history read with a cubic filter (Catmull-Rom, in five reads of the linear sampler) instead of a linear one: every frame the history is read between its pixels, and a linear read blurs it a little
// each time, so the blend would grow soft. The cubic one keeps edges sharp. It can overshoot a little, which the clamp to the neighbourhood takes out.
vec3 historyAt(vec2 at) {
    vec2 size = vec2(textureSize(history, 0));
    vec2 position = at * size;
    vec2 centre = floor(position - 0.5) + 0.5;
    vec2 f = position - centre;
    vec2 f2 = f * f;
    vec2 f3 = f2 * f;
    vec2 w0 = -0.5 * f3 + f2 - 0.5 * f;
    vec2 w1 = 1.5 * f3 - 2.5 * f2 + 1.0;
    vec2 w2 = -1.5 * f3 + 2.0 * f2 + 0.5 * f;
    vec2 w3 = 0.5 * f3 - 0.5 * f2;
    vec2 w12 = w1 + w2;
    vec2 at12 = (centre + w2 / w12) / size; // between the two middle pixels, where the linear read gives their weighted sum in one go
    vec2 at0 = (centre - 1.0) / size;
    vec2 at3 = (centre + 2.0) / size;
    vec3 sum = texture(history, vec2(at12.x, at0.y)).rgb * (w12.x * w0.y) + texture(history, vec2(at0.x, at12.y)).rgb * (w0.x * w12.y) + texture(history, at12).rgb * (w12.x * w12.y) +
               texture(history, vec2(at3.x, at12.y)).rgb * (w3.x * w12.y) + texture(history, vec2(at12.x, at3.y)).rgb * (w12.x * w3.y);
    float weight = w12.x * w0.y + w0.x * w12.y + w12.x * w12.y + w3.x * w12.y + w12.x * w3.y;
    return max(sum / weight, vec3(0.0));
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

    vec2 beforeUv = uv + motionAt(normalDepth, velocityImage, uv, push.reproject, vec2(push.projX, push.projY));
    bool inside = all(greaterThanEqual(beforeUv, vec2(0.0))) && all(lessThanEqual(beforeUv, vec2(1.0)));
    if (!inside) {
        outColor = vec4(expand(now), 1.0);
        return;
    }

    vec3 old = clamp(compress(historyAt(beforeUv)), low, high);
    outColor = vec4(expand(mix(now, old, push.keep)), 1.0);
}

#version 450
#extension GL_GOOGLE_include_directive : require

// Global illumination in screen space, the second step: what the rays found this frame is noisy, so it is blended with what the earlier frames found. Where a pixel was in the last frame comes from the
// velocity image (see motion.glsl), the result of last frame is read there, and brought inside the range of what this frame's neighbours found (3 by 3) so that light from something that moved or
// was uncovered is not trusted for long. Nine tenths of the history stays. The alpha (the share of the rays that met a surface) is blended the same way.
#include "motion.glsl"

layout(set = 0, binding = 0) uniform sampler2D rawLight;      // what the rays found this frame
layout(set = 0, binding = 1) uniform sampler2D history;       // the result of the last frame
layout(set = 0, binding = 2) uniform sampler2D normalDepth;   // w: the distance in front of the camera (0: nothing)
layout(set = 0, binding = 3) uniform sampler2D velocityImage; // where each point was in the last frame, as a step from where it is now

layout(push_constant) uniform Push {
    mat4 reproject;  // a point in this frame's camera space -> the last frame's clip space (for the sky, which the velocity image has nothing of)
    float projX;     // the projection's [0][0] and [1][1] (the second is negative)
    float projY;
    float keep;      // how much of the history stays (0: none, for the first frame)
    float unused;
} push;

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outLight;

void main() {
    vec4 now = texture(rawLight, uv);
    if (push.keep <= 0.0 || texture(normalDepth, uv).w <= 0.0) {
        outLight = now;
        return;
    }
    vec2 texel = 1.0 / vec2(textureSize(rawLight, 0));
    vec3 low = now.rgb;
    vec3 high = now.rgb;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            vec3 around = texture(rawLight, uv + vec2(x, y) * texel).rgb;
            low = min(low, around);
            high = max(high, around);
        }
    }
    vec2 before = uv + motionAt(normalDepth, velocityImage, uv, push.reproject, vec2(push.projX, push.projY));
    if (any(lessThan(before, vec2(0.0))) || any(greaterThan(before, vec2(1.0)))) {
        outLight = now;
        return;
    }
    vec4 old = texture(history, before);
    outLight = mix(now, vec4(clamp(old.rgb, low, high), old.a), push.keep);
}

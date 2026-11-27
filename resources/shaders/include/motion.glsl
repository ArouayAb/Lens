// Where a pixel was in the last frame, as a step from where it is now (picture units, so that `uv + step` finds it). Used by the passes that follow motion: temporal anti-aliasing and motion blur.
// The things that were drawn have it in the velocity image, with the matrices they had; what was not drawn (the sky) moves only as the camera does, which is worked out from the camera's two matrices.
//
// The velocity is taken from the pixel in the 3 by 3 around this one that is nearest to the camera, not from this one: at the edge of a moving thing the pixels of the thing then all carry its velocity
// (a pixel just outside the edge has the background's, which would drag the edge's colours from the wrong place).

const float MOTION_FAR = 1000.0; // what nothing drawn is taken to be: far enough that only the camera's turning moves it

// How a point in the picture moves when only the camera does. `reproject` takes a point in this frame's camera space to the clip space of the last frame; `projection` is the projection's [0][0] and [1][1].
vec2 cameraMotion(vec2 uv, float depth, mat4 reproject, vec2 projection) {
    float d = depth > 0.0 ? depth : MOTION_FAR;
    vec2 ndc = uv * 2.0 - 1.0;
    vec4 before = reproject * vec4(ndc.x * d / projection.x, ndc.y * d / projection.y, -d, 1.0);
    if (before.w <= 0.0) return vec2(0.0);
    return before.xy / before.w * 0.5 + 0.5 - uv;
}

vec2 motionAt(sampler2D normalDepth, sampler2D velocityImage, vec2 uv, mat4 reproject, vec2 projection) {
    vec2 texel = 1.0 / vec2(textureSize(normalDepth, 0));
    float nearest = 1.0e9;
    vec2 nearestAt = uv;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            vec2 at = uv + vec2(x, y) * texel;
            float d = texture(normalDepth, at).w;
            if (d > 0.0 && d < nearest) {
                nearest = d;
                nearestAt = at;
            }
        }
    }
    if (nearest < 1.0e9) return texture(velocityImage, nearestAt).rg;
    return cameraMotion(uv, 0.0, reproject, projection);
}

#version 450

// The last step of the ambient occlusion: the average of a 4 by 4 block of it (the size of the pattern the pass before turned its points by, so it comes out even), leaving out the pixels that
// are on a surface at another distance, so that the occlusion of a wall does not leak into the floor in front of it.

layout(set = 0, binding = 0) uniform sampler2D occlusion;
layout(set = 0, binding = 1) uniform sampler2D normalDepth;

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outOcclusion;

void main() {
    vec2 texel = 1.0 / vec2(textureSize(occlusion, 0));
    float centre = texture(normalDepth, uv).w;
    if (centre <= 0.0) {
        outOcclusion = vec4(1.0);
        return;
    }
    float sum = 0.0;
    float weight = 0.0;
    for (int y = -2; y < 2; ++y) {
        for (int x = -2; x < 2; ++x) {
            vec2 at = uv + vec2(float(x), float(y)) * texel; // the centres of the 4 by 4 pixels around this one: every turn of the pattern once
            float depth = texture(normalDepth, at).w;
            float same = (depth > 0.0 && abs(depth - centre) < 0.05 * centre) ? 1.0 : 0.0;
            sum += texture(occlusion, at).r * same;
            weight += same;
        }
    }
    outOcclusion = vec4(vec3(weight > 0.0 ? sum / weight : texture(occlusion, uv).r), 1.0);
}

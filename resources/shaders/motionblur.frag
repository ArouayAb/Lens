#version 450

// Motion blur from the camera's movement. Where each pixel was in the last frame is worked out from its distance in front of the camera (the depth image) and how the camera moved, the same way the
// temporal anti-aliasing does; the picture is then averaged along the line from there to here, centred on the pixel: a camera that moves or turns smears the picture along its motion, the near things
// more than the far, and the sky only when the camera turns. `strength` is how much of the frame's movement is in the line (a shutter open for that share of the frame). The line is cut to `maxPixels`
// so a jump of the camera does not wipe the picture out. Only the camera is followed: a thing that moves by itself is not blurred.

layout(set = 0, binding = 0) uniform sampler2D sceneColor;
layout(set = 0, binding = 1) uniform sampler2D normalDepth; // w: the distance in front of the camera (0: nothing)

layout(push_constant) uniform Push {
    mat4 reproject;   // a point in this frame's camera space -> the last frame's clip space
    float projX;      // the projection's [0][0] and [1][1] (the second is negative)
    float projY;
    float strength;   // the share of the frame's movement in the line, 0 to 1
    float maxPixels;  // the longest the line is, in pixels
} push;

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outColor;

const int TAPS = 12;
const float FAR = 1000.0; // what nothing drawn (the sky) is taken to be: far enough that only the camera's turning moves it

void main() {
    vec3 centre = texture(sceneColor, uv).rgb;
    vec2 size = vec2(textureSize(sceneColor, 0));
    float depth = texture(normalDepth, uv).w;
    float d = depth > 0.0 ? depth : FAR;
    vec2 ndc = uv * 2.0 - 1.0;
    vec4 before = push.reproject * vec4(ndc.x * d / push.projX, ndc.y * d / push.projY, -d, 1.0);
    if (before.w <= 0.0) {
        outColor = vec4(centre, 1.0);
        return;
    }
    vec2 line = (before.xy / before.w * 0.5 + 0.5 - uv) * push.strength; // in picture units, from here to where it was
    float pixels = length(line * size);
    if (pixels < 0.5) {
        outColor = vec4(centre, 1.0); // not moving: as it is
        return;
    }
    line *= min(1.0, push.maxPixels / pixels);
    float noise = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))); // each pixel starts a different share of a step in: the grain is fine and not bands
    vec3 sum = vec3(0.0);
    for (int i = 0; i < TAPS; ++i) {
        float t = (float(i) + noise) / float(TAPS) - 0.5;
        sum += texture(sceneColor, clamp(uv + line * t, vec2(0.0), vec2(1.0))).rgb;
    }
    outColor = vec4(sum / float(TAPS), 1.0);
}

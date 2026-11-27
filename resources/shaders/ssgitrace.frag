#version 450
#extension GL_GOOGLE_include_directive : require

// Global illumination in screen space, the first step: for each pixel (of an image half the size of the picture), four rays go out over the half sphere above the surface, spread by the cosine so that
// the ones near the normal are the most (the way diffuse light arrives), turned a different way in each pixel and in each frame. Each ray is marched through the depth image in eight steps that grow, and
// where it passes behind what the picture shows it has found a surface: if that faces the ray, the light it gives off is read from the picture of the LAST frame (the scene of this one is not drawn
// yet), at the place that point was in the last frame (its velocity). What a ray does not find (it leaves the picture, or goes on for the whole radius) gives nothing: the sky and the ambient light are
// in the lighting already. The result is the average of what the rays found, fading with the distance: the light a surface of any colour would take in, to be multiplied by its colour by the scene's shader.
// The alpha is how many of the rays met a surface (of the four): the share of the hemisphere that the picture knows, where the scene's shader uses the light found here and not the light from further away (the
// baked light probes), which would count the same wall twice. It is noisy (four rays): the next steps filter it over frames and over the neighbours.
#include "octahedral.glsl"

layout(set = 0, binding = 0) uniform sampler2D radiance;      // the last frame's picture, in HDR
layout(set = 0, binding = 1) uniform sampler2D normalDepth;   // xy: the normal in camera space (octahedral), z: the reflectivity, w: the distance in front of the camera (0: nothing)
layout(set = 0, binding = 2) uniform sampler2D velocityImage; // where each point was in the last frame, as a step from where it is now

layout(push_constant) uniform Push {
    vec4 camera; // x, y: the projection's [0][0] and [1][1] (the second is negative), z: how far a ray goes in metres, w: how much of the light is kept
    vec4 frame;  // x: the number of the frame (so the rays change from frame to frame)
} push;

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outLight;

const int RAYS = 4;
const int STEPS = 8;
const float MAX_LIGHT = 16.0; // a lamp brighter than this found by one ray would be a firefly

// Where, on the picture (0..1), a point in camera space is, and how far in front of the camera it is.
vec3 toScreen(vec3 point) {
    float depth = -point.z;
    return vec3(vec2(push.camera.x * point.x, push.camera.y * point.y) / depth * 0.5 + 0.5, depth);
}

float gradientNoise(vec2 pixel, float frame) {
    return fract(52.9829189 * fract(dot(pixel + 5.588238 * frame, vec2(0.06711056, 0.00583715))));
}

void main() {
    vec4 here = texture(normalDepth, uv);
    outLight = vec4(0.0);
    if (here.w <= 0.0) return; // nothing here (the sky)

    vec3 normal = octahedralDecode(here.xy);
    vec2 ndc = uv * 2.0 - 1.0;
    vec3 position = vec3(ndc.x * here.w / push.camera.x, ndc.y * here.w / push.camera.y, -here.w);
    float radius = push.camera.z;

    // A frame of directions around the normal.
    vec3 helper = abs(normal.y) < 0.99 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 tangent = normalize(cross(helper, normal));
    vec3 bitangent = cross(normal, tangent);

    float frameNumber = push.frame.x;
    float n1 = gradientNoise(gl_FragCoord.xy, frameNumber);
    float n2 = gradientNoise(gl_FragCoord.xy + 17.0, frameNumber);
    vec3 sum = vec3(0.0);
    float met = 0.0; // the rays that met a surface
    for (int i = 0; i < RAYS; ++i) {
        float u1 = (float(i) + n1) / float(RAYS);        // one ray in each quarter of the cosine
        float u2 = fract(n2 + float(i) * 0.754877666);   // and spread around
        float r = sqrt(u1);
        float phi = 6.2831853 * u2;
        vec3 direction = tangent * (r * cos(phi)) + bitangent * (r * sin(phi)) + normal * sqrt(1.0 - u1);
        for (int j = 0; j < STEPS; ++j) {
            float along = (float(j) + 1.0 + n1 * 0.5) / float(STEPS);
            float t = radius * along * along;             // steps that grow: the near ones matter most
            vec3 seen = toScreen(position + normal * 0.03 + direction * t);
            if (seen.z <= 0.05 || any(lessThan(seen.xy, vec2(0.0))) || any(greaterThan(seen.xy, vec2(1.0)))) break;
            vec4 surface = texture(normalDepth, seen.xy);
            float gap = seen.z - surface.w; // positive: the ray is behind what the picture shows here
            if (surface.w > 0.0 && gap > 0.0 && gap < t * 0.5 + 0.2) {
                met += 1.0; // whichever side it shows, this direction is known: the light further away does not come from it
                vec3 hitNormal = octahedralDecode(surface.xy);
                if (dot(hitNormal, direction) < 0.0) { // it faces the ray: it is lit on this side
                    vec2 before = seen.xy + texture(velocityImage, seen.xy).rg;
                    vec3 light = min(texture(radiance, before).rgb, vec3(MAX_LIGHT));
                    float fade = 1.0 - along * along;     // less from far away
                    sum += light * fade;
                }
                break; // whatever it faces, the ray has met a surface: nothing is seen past it
            }
        }
    }
    outLight = vec4(sum / float(RAYS) * push.camera.w, met / float(RAYS));
}

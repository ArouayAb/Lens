#version 450
#extension GL_GOOGLE_include_directive : require

// Reflections from the picture itself: for each pixel of a surface that reflects, a ray goes from the point along the mirror direction, in steps through the view, and where it passes behind something
// the depth image shows, that is what the surface reflects: its colour is read from the scene image. The hit is refined by halving the last step five times. What the ray cannot find (it leaves the
// picture, or turns toward the camera, or goes on for too far) reflects nothing: the sky and the environment are in the scene's own lighting already. The result is the light to add, already weighted
// by how much the surface reflects and how much to trust the hit.
#include "octahedral.glsl"

layout(set = 0, binding = 0) uniform sampler2D sceneColor;  // the scene, in HDR, after the whole of it is drawn
layout(set = 0, binding = 1) uniform sampler2D normalDepth; // xy: the normal in camera space (octahedral), z: the reflectivity, w: the distance in front of the camera (0: nothing)

layout(push_constant) uniform Push {
    float projX;     // the projection's [0][0] and [1][1] (the second is negative)
    float projY;
    float distance;  // how far a ray goes, in metres
    float intensity; // multiplies the reflections
} push;

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outReflection;

const int STEPS = 48;
const int REFINEMENTS = 5;

// Where, on the picture (0..1), a point in camera space is, and how far in front of the camera it is.
vec3 toScreen(vec3 point) {
    float depth = -point.z;
    return vec3(vec2(push.projX * point.x, push.projY * point.y) / depth * 0.5 + 0.5, depth);
}

void main() {
    vec4 here = texture(normalDepth, uv);
    outReflection = vec4(0.0, 0.0, 0.0, 1.0);
    if (here.w <= 0.0 || here.z <= 0.001) return; // nothing here, or a surface that does not reflect

    vec3 normal = octahedralDecode(here.xy);
    vec2 ndc = uv * 2.0 - 1.0;
    vec3 position = vec3(ndc.x * here.w / push.projX, ndc.y * here.w / push.projY, -here.w);
    vec3 toPoint = normalize(position);          // from the eye to the point
    vec3 ray = reflect(toPoint, normal);
    float away = smoothstep(0.0, 0.2, -ray.z);   // a ray that comes back toward the camera cannot find what is seen
    if (away <= 0.0) return;

    float stepLength = push.distance / float(STEPS);
    ivec2 cell = ivec2(gl_FragCoord.xy) & 3;
    float jitter = fract(float(cell.x * 4 + cell.y) * 0.618034) ; // the start moved a different part of a step in each pixel of a 4 by 4 block, so a thin thing is not missed along a line
    float thickness = stepLength * 2.0 + 0.1;

    vec3 point = position + ray * (stepLength * (0.25 + 0.75 * jitter));
    bool found = false;
    vec3 hit = vec3(0.0);
    float travelled = 0.0;
    for (int i = 0; i < STEPS; ++i) {
        vec3 seen = toScreen(point);
        if (seen.z <= 0.05 || any(lessThan(seen.xy, vec2(0.0))) || any(greaterThan(seen.xy, vec2(1.0)))) break;
        float surface = texture(normalDepth, seen.xy).w;
        float gap = seen.z - surface; // positive: the ray is behind what the picture shows here
        if (surface > 0.0 && gap > 0.0 && gap < thickness) {
            // Between the point before and this one: halve it, keeping the part that is still in front.
            vec3 near = point - ray * stepLength;
            vec3 far = point;
            for (int r = 0; r < REFINEMENTS; ++r) {
                vec3 middle = 0.5 * (near + far);
                vec3 onScreen = toScreen(middle);
                float depthThere = texture(normalDepth, onScreen.xy).w;
                if (depthThere > 0.0 && onScreen.z > depthThere) far = middle; else near = middle;
            }
            hit = toScreen(far);
            travelled = length(far - position);
            found = true;
            break;
        }
        point += ray * stepLength;
    }
    if (!found) return;

    vec2 edge = min(hit.xy, 1.0 - hit.xy) * 8.0;  // fades out at the border of the picture, where less is known
    float fade = clamp(min(edge.x, edge.y), 0.0, 1.0);
    float reach = 1.0 - clamp(travelled / push.distance, 0.0, 1.0);
    fade *= reach * reach * away;
    // How much of it: what the surface reflects, more at a slant (Schlick).
    float slant = 1.0 - clamp(dot(normal, -toPoint), 0.0, 1.0);
    float amount = clamp(here.z * (1.0 + 4.0 * pow(slant, 5.0)), 0.0, 1.0);
    outReflection = vec4(texture(sceneColor, hit.xy).rgb * (amount * fade * push.intensity), 1.0);
}

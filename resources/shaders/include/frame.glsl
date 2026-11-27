// Data that is the same for every object in a frame: the camera and the lights. Shared by the vertex and the fragment
// shader of the mesh pipeline, so the two cannot disagree about it. Must match FrameUniforms in internal/engine/Renderer.hpp
// (the sizes are checked there with static_asserts).

const uint MAX_POINT_LIGHTS = 16;

struct PointLight {
    vec4 positionRadius; // xyz: where it is, w: how far it reaches
    vec4 colorIntensity; // rgb: colour times intensity (linear light)
};

layout(set = 0, binding = 0) uniform FrameData {
    mat4 view;
    mat4 projection;
    vec4 lightDirection;   // xyz: the direction the directional light travels
    vec4 lightColor;       // rgb: colour times intensity of the directional light (black if there is none)
    vec4 ambient;          // rgb: light that reaches everything from everywhere
    uvec4 counts;          // x: how many of the point lights below are used
    mat4 lightViewProjection; // world -> the directional light's shadow map (x, y: -1..1 across it, z: depth 0..1)
    vec4 shadowParams;     // x: 1 if there is a shadow map to look at (0: nothing is in shadow), y: size of a pixel of it (0..1), z: depth bias, w: normal offset (world units)
    vec4 cameraPosition;   // xyz: where the camera is
    vec4 environmentParams; // x: 1 if the scene's environment lights things and is reflected by them, y: the last level of the blurred cube (what the roughest surface reads), z: multiplies the light of the sky, w: 1 if the sky is the background
    mat4 inverseViewProjection; // clip space -> world, to find what direction a pixel of the background looks in
    vec4 sh[9];            // the light the sky gives a surface, as the nine numbers of SphericalHarmonics.hpp (xyz: red, green, blue)
    PointLight pointLights[MAX_POINT_LIGHTS];
} frame;

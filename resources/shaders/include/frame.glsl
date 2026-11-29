// Data that is the same for every object in a frame: the camera and the lights. Shared by the vertex and the fragment
// shader of the mesh pipeline, so the two cannot disagree about it. Must match FrameUniforms in internal/engine/Renderer.hpp
// (the sizes are checked there with static_asserts).

const uint MAX_POINT_LIGHTS = 128;
const uint MAX_CASCADES = 4; // must match maxShadowCascades in internal/engine/ShadowMath.hpp

// The point lights that reach each part of the picture: 16 by 9 tiles, a mask of 128 bits (a uvec4, a bit for each light) for every tile: no light is ever left out of a tile. Must match
// internal/engine/lighting/LightTiles.hpp.
const uint TILES_X = 16;
const uint TILES_Y = 9;

struct PointLight {
    vec4 positionRadius; // xyz: where it is, w: how far it reaches
    vec4 colorIntensity; // rgb: colour times intensity (linear light), a: the cosine of the inner half angle of a spot light
    vec4 spot;           // xyz: the way a spot light points (length 1), w: the cosine of its outer half angle (-2: a point light, no cone)
};

layout(set = 0, binding = 0) uniform FrameData {
    mat4 view;
    mat4 projection;
    vec4 lightDirection;   // xyz: the direction the directional light travels
    vec4 lightColor;       // rgb: colour times intensity of the directional light (black if there is none)
    vec4 ambient;          // rgb: light that reaches everything from everywhere
    uvec4 counts;          // x: how many of the point lights below are used, y and z: the size of the picture in pixels
    mat4 lightViewProjection[MAX_CASCADES]; // world -> each cascade of the sun's shadow map (x, y: -1..1 across it, z: depth 0..1)
    vec4 cascadeSplits;     // where each cascade ends: its distance in front of the camera
    vec4 cascadeBlendStart; // where each starts to blend into the next (the last: into light)
    vec4 cascadeParams[MAX_CASCADES]; // x: depth bias, y: normal offset (world units), z: size of a pixel of the map (0..1), w: how deep the cascade is (world units)
    vec4 cascadeAtlas[MAX_CASCADES];  // xy: where the cascade's tile starts in the map (0..1), z: how much of the map it is across, w: how much of the world a pixel of it covers
    vec4 shadowParams;     // x: how many cascades there are (0: nothing is in shadow), y: the tangent of half the size of the sun in the sky (0: a point)
    vec4 cameraPosition;   // xyz: where the camera is
    vec4 environmentParams; // x: 1 if the scene's environment lights things and is reflected by them, y: the last level of the blurred cube (what the roughest surface reads), z: multiplies the light of the sky, w: 1 if the sky is the background
    mat4 inverseViewProjection; // clip space -> world, to find what direction a pixel of the background looks in
    vec4 sh[9];            // the light the sky gives a surface, as the nine numbers of SphericalHarmonics.hpp (xyz: red, green, blue)
    vec4 probeMin;         // xyz: the corner of the light probe volume with the least coordinates, w: its intensity
    vec4 probeSize;        // xyz: its size in metres
    vec4 probeCounts;      // xyz: probes along each axis, w: 1 when there are probes (0: none, and the rest is not read)
    vec4 fogColor;         // rgb: the colour of the fog
    vec4 fogParams;        // x: the density (0: no fog), y: where it starts (metres from the camera), z: the height falloff
    PointLight pointLights[MAX_POINT_LIGHTS];
    uvec4 lightTiles[TILES_X * TILES_Y]; // the mask of the lights of each tile: a uvec4, bit (light % 32) of component (light / 32)
    mat4 previousViewProjection; // last frame's projection times view, without the shift of temporal anti-aliasing: where things were
    vec4 motionParams;     // xy: the shift of this frame's projection in clip space (the velocity takes it out)
} frame;

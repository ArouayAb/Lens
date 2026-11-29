#version 450
#extension GL_GOOGLE_include_directive : require

#include "frame.glsl"
#include "fog.glsl"
#include "lodfade.glsl"

// The material (set 1). Must match MaterialUniforms in internal/engine/MaterialUniforms.hpp.
layout(set = 1, binding = 0) uniform MaterialData {
    vec4 baseColor;  // rgb: colour factor, a: opacity
    vec4 emissive;   // rgb: emitted light, a: strength of the normal map
    vec4 params;     // x: metallic, y: roughness, z: occlusion strength, w: alpha cutoff
    uvec4 modes;     // x: alpha mode (0 opaque, 1 mask, 2 blend)
} material;
layout(set = 1, binding = 1) uniform sampler2D baseColorMap;
layout(set = 1, binding = 2) uniform sampler2D metallicRoughnessMap; // green: roughness, blue: metallic
layout(set = 1, binding = 3) uniform sampler2D normalMap;
layout(set = 1, binding = 4) uniform sampler2D emissiveMap;
layout(set = 1, binding = 5) uniform sampler2D occlusionMap;       // red

// The directional light's shadow map (set 0, binding 1): a depth texture; the red channel is the depth the light saw. It is compared here in the
// shader (not by the sampler: comparing samplers are not available on every platform). It is declared here and not in frame.glsl because only this
// shader looks at it (a declared binding counts as used when the shaders are checked against the pipeline).
layout(set = 0, binding = 1) uniform sampler2D shadowMap;

// The blurred cube of the scene's environment (set 0, binding 2): level 0 is the sky as it is, the last level the sky blurred as much as the roughest
// surface does. Declared here because only this shader reads it.
layout(set = 0, binding = 2) uniform samplerCube environmentSpecular;
layout(set = 0, binding = 5) uniform sampler2D lightProbes; // the baked probes (one black pixel and not read when there are none)
layout(set = 0, binding = 6) uniform sampler2D indirectLight; // rgb: the light that bounced off what is on the screen (global illumination), a: the share of the rays that met a surface; half the size of the picture, and clear (one pixel) when there is none
layout(set = 0, binding = 4) uniform sampler2D ambientOcclusion; // 1 where nothing hides the sky (white and one pixel when there is no ambient occlusion)

layout(location = 0) in vec3 worldNormal;
layout(location = 1) in vec2 uv;
layout(location = 2) in vec3 worldPosition;
layout(location = 3) in vec4 worldTangent;
layout(location = 4) in flat float fade;

layout(location = 0) out vec4 outColor;

const float PI = 3.14159265359;

// The light a surface that faces `n` collects from the whole sky, as a number to multiply its colour by (the nine numbers of the sky: see
// SphericalHarmonics.hpp for what they are).
#include "probes.glsl"

vec3 skyDiffuse(vec3 n) {
    float basis[9] = float[9](0.282095, 0.488603 * n.y, 0.488603 * n.z, 0.488603 * n.x, 1.092548 * n.x * n.y, 1.092548 * n.y * n.z,
                              0.315392 * (3.0 * n.z * n.z - 1.0), 1.092548 * n.x * n.z, 0.546274 * (n.x * n.x - n.y * n.y));
    vec3 light = vec3(0.0);
    for (int i = 0; i < 9; ++i) light += frame.sh[i].xyz * basis[i];
    return max(light, vec3(0.0)); // the nine numbers ring a little below zero next to a bright edge
}

// Sixteen points spread evenly over a disc of radius 1 (a Poisson disc): where the soft shadow's filter looks. Fewer than a grid needs for the same blur, and with no lines of them.
const vec2 DISC[16] = vec2[16](
    vec2(-0.94201624, -0.39906216), vec2(0.94558609, -0.76890725), vec2(-0.09418410, -0.92938870), vec2(0.34495938, 0.29387760),
    vec2(-0.91588581, 0.45771432), vec2(-0.81544232, -0.87912464), vec2(-0.38277543, 0.27676845), vec2(0.97484398, 0.75648379),
    vec2(0.44323325, -0.97511554), vec2(0.53742981, -0.47373420), vec2(-0.26496911, -0.41893023), vec2(0.79197514, 0.19090188),
    vec2(-0.24188840, 0.99706507), vec2(-0.81409955, 0.91437590), vec2(0.19984126, 0.78641367), vec2(0.14383161, -0.14100790));

// A number from 0 to 1 that is different for neighbouring pixels without a pattern the eye picks out (interleaved gradient noise). It turns the disc a little differently at each pixel, so the
// sixteen points are not seen as banding but as fine grain.
float pixelNoise(vec2 pixel) {
    return fract(52.9829189 * fract(dot(pixel, vec2(0.06711056, 0.00583715))));
}

// How much of the directional light reaches a point, by one cascade of the shadow map: 1 in the light, 0 in shadow. Soft shadows, as the sun is not a point: a point on a surface sees the sun as a
// disc, and the shadow edge is as wide as that disc is where the blocker is above the surface (percentage-closer soft shadows):
//   1. look around the point for what is nearer to the light than it (the blockers) and take their mean depth: the further above the point they are, the wider the blur;
//   2. blur by that much, taking the fraction of the sixteen points of a disc that are not shadowed.
// The point is moved a little along the surface's normal first, so a surface does not shadow itself, and nothing is read outside the cascade's tile. Points outside the cascade are lit.
float cascadeVisibility(uint cascade, vec3 position, vec3 normal) {
    vec4 params = frame.cascadeParams[cascade];
    vec4 atlas = frame.cascadeAtlas[cascade];
    vec4 inLight = frame.lightViewProjection[cascade] * vec4(position + normal * params.y, 1.0);
    vec3 coordinate = vec3(inLight.xy * 0.5 + 0.5, inLight.z);
    if (any(lessThan(coordinate.xy, vec2(0.0))) || any(greaterThan(coordinate.xy, vec2(1.0))) || coordinate.z > 1.0) return 1.0;

    vec2 tileStart = atlas.xy;
    float pixel = params.z;
    vec2 inMap = tileStart + coordinate.xy * atlas.z;
    vec2 lowest = tileStart + vec2(0.5 * pixel);
    vec2 highest = tileStart + vec2(atlas.z - 0.5 * pixel);
    float receiver = coordinate.z;
    float turn = pixelNoise(gl_FragCoord.xy) * 6.2831853;
    mat2 spin = mat2(cos(turn), sin(turn), -sin(turn), cos(turn));

    // How far, in pixels of the map, the blur can reach: the sun's size over the whole way from the light to the point, and never more than 12 pixels or less than a pixel and a half.
    const float widest = 12.0;
    float metresPerDepth = params.w;
    float worldPerPixel = atlas.w;
    float tanHalf = frame.shadowParams.y;
    float searchPixels = clamp(tanHalf * receiver * metresPerDepth / worldPerPixel, 1.5, widest);

    float blockerDepth = 0.0;
    float blockers = 0.0;
    for (int i = 0; i < 16; ++i) {
        vec2 around = clamp(inMap + spin * DISC[i] * searchPixels * pixel, lowest, highest);
        float stored = texture(shadowMap, around).r;
        if (stored < receiver - params.x) {
            blockerDepth += stored;
            blockers += 1.0;
        }
    }
    if (blockers < 0.5) return 1.0; // nothing between this point and the light, as far as the blur can reach

    // The blur: how far the blockers are above the point (in metres), times how wide the sun is, over the size of a pixel. At least a pixel, so that the edge is never a staircase.
    float above = (receiver - blockerDepth / blockers) * metresPerDepth;
    float blurPixels = clamp(above * tanHalf / worldPerPixel, 1.0, widest);
    // A wide blur reads the map far from the point, where a tilted surface is deeper or shallower than the point: the bias grows with it, so that the surface does not shadow itself.
    float bias = params.x * (1.0 + 0.5 * blurPixels);
    float lit = 0.0;
    for (int i = 0; i < 16; ++i) {
        vec2 around = clamp(inMap + spin * DISC[i] * blurPixels * pixel, lowest, highest);
        lit += texture(shadowMap, around).r >= receiver - bias ? 1.0 : 0.0;
    }
    return lit / 16.0;
}

// How much of the directional light reaches a point: the cascade that its distance from the camera is in, blended into the next near where they meet (the last one into light, where the
// shadows end). Beyond the shadows everything is lit.
float sunVisibility(vec3 position, vec3 normal) {
    uint count = uint(frame.shadowParams.x + 0.5);
    if (count == 0u) return 1.0;
    float depth = -(frame.view * vec4(position, 1.0)).z;
    uint cascade = 0u;
    while (cascade + 1u < count && depth > frame.cascadeSplits[cascade]) ++cascade;
    if (depth > frame.cascadeSplits[cascade]) return 1.0; // past the last: lit
    float visibility = cascadeVisibility(cascade, position, normal);
    float start = frame.cascadeBlendStart[cascade];
    if (depth > start) {
        float blend = (depth - start) / max(frame.cascadeSplits[cascade] - start, 1e-4);
        float next = cascade + 1u < count ? cascadeVisibility(cascade + 1u, position, normal) : 1.0;
        visibility = mix(visibility, next, blend);
    }
    return visibility;
}

// How many of the tiny mirrors that make up the surface face the half-way direction (GGX). Rough surfaces spread them out.
float distribution(float NdotH, float alpha) {
    float a2 = alpha * alpha;
    float d = NdotH * NdotH * (a2 - 1.0) + 1.0;
    return a2 / (PI * d * d);
}

// How much the tiny bumps of the surface hide each other from the light or the eye (Smith, with Schlick's form).
float geometry(float x, float k) {
    return x / (x * (1.0 - k) + k);
}

// The light one source gives to this point, as diffuse plus a specular highlight. `radiance` is colour times attenuation. Light amounts
// in Lens are already multiplied by pi (a white surface under a white light of intensity 1 shows white), hence the factor on the highlight.
vec3 direct(vec3 N, vec3 V, vec3 L, vec3 radiance, vec3 diffuseColor, vec3 F0, float roughness) {
    float NdotL = dot(N, L);
    if (NdotL <= 0.0) {
        return vec3(0.0);
    }
    vec3 H = normalize(V + L);
    float NdotV = max(dot(N, V), 0.0001);
    float NdotH = max(dot(N, H), 0.0);
    float VdotH = max(dot(V, H), 0.0);

    float alpha = roughness * roughness;
    float k = (roughness + 1.0) * (roughness + 1.0) / 8.0;
    float D = distribution(NdotH, alpha);
    float G = geometry(NdotL, k) * geometry(NdotV, k);
    vec3 F = F0 + (1.0 - F0) * pow(1.0 - VdotH, 5.0); // more mirror-like at grazing angles
    vec3 specular = D * G * F / (4.0 * NdotL * NdotV) * PI;
    return ((1.0 - F) * diffuseColor + specular) * radiance * NdotL;
}

// A stand-in for light from all around (Karis): how much ambient light a surface reflects towards the eye.
vec3 ambientSpecular(vec3 F0, float roughness, float NdotV) {
    const vec4 c0 = vec4(-1.0, -0.0275, -0.572, 0.022);
    const vec4 c1 = vec4(1.0, 0.0425, 1.04, -0.04);
    vec4 r = roughness * c0 + c1;
    float a004 = min(r.x * r.x, exp2(-9.28 * NdotV)) * r.x + r.y;
    vec2 AB = vec2(-1.04, 1.04) * a004 + r.zw;
    return F0 * AB.x + AB.y;
}

void main() {
    if (!lodKeep(fade, gl_FragCoord.xy)) discard; // the other level of detail has this pixel
    vec4 base = texture(baseColorMap, uv) * material.baseColor;
    if (material.modes.x == 1u && base.a < material.params.w) {
        discard; // cut out
    }
    vec4 packedMaterial = texture(metallicRoughnessMap, uv);
    float metallic = clamp(material.params.x * packedMaterial.b, 0.0, 1.0);
    float roughness = clamp(material.params.y * packedMaterial.g, 0.045, 1.0); // a perfect mirror would need a perfect light to show
    float occlusion = 1.0 + material.params.z * (texture(occlusionMap, uv).r - 1.0);
    occlusion *= texture(ambientOcclusion, gl_FragCoord.xy / vec2(frame.counts.yz)).r; // and what hides the sky around it, from the picture (ambient light only)

    // The surface frame: normal, and the two directions along the texture. A normal map tilts the normal inside that frame.
    vec3 N = normalize(worldNormal);
    vec3 T = worldTangent.xyz - N * dot(N, worldTangent.xyz);
    vec3 B = vec3(0.0);
    bool hasFrame = dot(T, T) > 1e-10;
    if (hasFrame) {
        T = normalize(T);
        B = cross(N, T) * worldTangent.w;
    }
    if (!gl_FrontFacing) { // the back of a double-sided surface faces the other way
        N = -N;
        T = -T;
        B = -B;
    }
    if (hasFrame) {
        vec3 tangentNormal = texture(normalMap, uv).xyz * 2.0 - 1.0;
        tangentNormal.xy *= material.emissive.a;
        N = normalize(mat3(T, B, N) * tangentNormal);
    }

    vec3 cameraPosition = -(transpose(mat3(frame.view)) * frame.view[3].xyz);
    vec3 V = normalize(cameraPosition - worldPosition);

    // Metals have no diffuse colour: their colour is the colour of the reflection.
    vec3 diffuseColor = base.rgb * (1.0 - metallic);
    vec3 F0 = mix(vec3(0.04), base.rgb, metallic);

    // Ambient light reaches everything; occlusion darkens it in creases. With an environment it is the sky: the light from all around for the
    // diffuse part, and the reflection of the sky, blurred as much as the roughness says, for the shiny part (which is all a metal has).
    vec3 light;
    if (frame.environmentParams.x > 0.5) {
        vec3 reflection = textureLod(environmentSpecular, reflect(-V, N), roughness * frame.environmentParams.y).rgb;
        light = (skyDiffuse(N) * diffuseColor + reflection * ambientSpecular(F0, roughness, max(dot(N, V), 0.0))) * frame.environmentParams.z * occlusion;
    } else {
        light = frame.ambient.rgb * (diffuseColor + ambientSpecular(F0, roughness, max(dot(N, V), 0.0))) * occlusion;
    }
    vec4 indirect = texture(indirectLight, gl_FragCoord.xy / vec2(frame.counts.yz)); // rgb: the light that bounced off what is on the screen, a: the share of the directions where the screen knows what is there
    // Light probes: inside their box the light they baked replaces the sky's or the ambient light for diffuse surfaces (blended out one cell beyond the box). Where the picture knows what is near (the rays of
    // the global illumination met it), that light is what the global illumination has found, and the probes give only the rest: otherwise a wall next to the surface would be counted twice, once in the probe
    // (which was baked with it) and once by the rays.
    if (frame.probeCounts.w > 0.5) {
        float probeWeight;
        vec3 probes = probeIndirect(worldPosition, N, probeWeight);
        if (probeWeight > 0.0) {
            vec3 replaced = frame.environmentParams.x > 0.5 ? skyDiffuse(N) * frame.environmentParams.z : frame.ambient.rgb;
            light += (probes * frame.probeMin.w * (1.0 - indirect.a) - replaced) * probeWeight * diffuseColor * occlusion;
        }
    }
    // Global illumination: the light other things on the screen bounce onto this one, found by the rays of the pass before the scene; a surface of any colour takes in as much as its own colour keeps.
    light += indirect.rgb * diffuseColor;
    light += direct(N, V, -normalize(frame.lightDirection.xyz), frame.lightColor.rgb * sunVisibility(worldPosition, N), diffuseColor, F0, roughness);

    // Only the lights that reach this part of the picture: the mask of the tile this pixel is in.
    uvec2 tile = min(uvec2(gl_FragCoord.xy * vec2(float(TILES_X), float(TILES_Y)) / vec2(frame.counts.yz)), uvec2(TILES_X - 1u, TILES_Y - 1u));
    uvec4 mask = frame.lightTiles[tile.y * TILES_X + tile.x]; // one bit for each light that reaches the tile: 128 bits, no light is left out
    for (uint part = 0u; part < 4u; ++part) {
        uint bits = mask[part];
        while (bits != 0u) {
            uint i = part * 32u + uint(findLSB(bits));
            bits &= bits - 1u; // this light is done
            vec3 toLight = frame.pointLights[i].positionRadius.xyz - worldPosition;
            float radius = frame.pointLights[i].positionRadius.w;
            float distance2 = dot(toLight, toLight);
            if (distance2 >= radius * radius) continue; // beyond its reach the light is nothing: skip the whole of the lighting for it
            float distance = sqrt(distance2);
            // Fades smoothly to nothing at the radius, and with the square of the distance before that.
            float ratio2 = distance2 / (radius * radius);
            float window = 1.0 - ratio2 * ratio2;
            float attenuation = window * window / (distance * distance + 1.0);
            // A spot light: full inside the inner cone, fading to nothing at the outer one (squared, a soft edge). A point light has no cone.
            vec4 spot = frame.pointLights[i].spot;
            if (spot.w > -1.5) {
                float inCone = dot(spot.xyz, -toLight / max(distance, 0.0001));
                float fade = clamp((inCone - spot.w) / max(frame.pointLights[i].colorIntensity.w - spot.w, 1e-4), 0.0, 1.0);
                attenuation *= fade * fade;
            }
            light += direct(N, V, toLight / max(distance, 0.0001), frame.pointLights[i].colorIntensity.rgb * attenuation, diffuseColor, F0, roughness);
        }
    }

    vec3 emitted = material.emissive.rgb * texture(emissiveMap, uv).rgb;
    // The fog takes the colour out of what is far and puts its own in (the sky is not fogged).
    outColor = vec4(mix(light + emitted, frame.fogColor.rgb, fogAmount(worldPosition)), material.modes.x == 2u ? base.a : 1.0);
}

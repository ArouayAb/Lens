#version 450
#extension GL_GOOGLE_include_directive : require

#include "frame.glsl"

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

layout(location = 0) in vec3 worldNormal;
layout(location = 1) in vec2 uv;
layout(location = 2) in vec3 worldPosition;
layout(location = 3) in vec4 worldTangent;

layout(location = 0) out vec4 outColor;

const float PI = 3.14159265359;

// The light a surface that faces `n` collects from the whole sky, as a number to multiply its colour by (the nine numbers of the sky: see
// SphericalHarmonics.hpp for what they are).
vec3 skyDiffuse(vec3 n) {
    float basis[9] = float[9](0.282095, 0.488603 * n.y, 0.488603 * n.z, 0.488603 * n.x, 1.092548 * n.x * n.y, 1.092548 * n.y * n.z,
                              0.315392 * (3.0 * n.z * n.z - 1.0), 1.092548 * n.x * n.z, 0.546274 * (n.x * n.x - n.y * n.y));
    vec3 light = vec3(0.0);
    for (int i = 0; i < 9; ++i) light += frame.sh[i].xyz * basis[i];
    return max(light, vec3(0.0)); // the nine numbers ring a little below zero next to a bright edge
}

// How much of the directional light reaches a point: 1 in the light, 0 in shadow. Looks the point up in the light's shadow map (moved a little along
// the surface's normal, so a surface does not shadow itself), and takes the mean of 3 by 3 comparisons so that edges are soft. Points outside the
// map are lit.
float sunVisibility(vec3 position, vec3 normal) {
    if (frame.shadowParams.x < 0.5) return 1.0;
    vec4 inLight = frame.lightViewProjection * vec4(position + normal * frame.shadowParams.w, 1.0);
    vec3 coordinate = vec3(inLight.xy * 0.5 + 0.5, inLight.z);
    if (any(lessThan(coordinate.xy, vec2(0.0))) || any(greaterThan(coordinate.xy, vec2(1.0))) || coordinate.z > 1.0) return 1.0;
    float lit = 0.0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            vec2 around = coordinate.xy + vec2(float(x), float(y)) * frame.shadowParams.y;
            // Lit if nothing the light saw is nearer than this point (less a little bias).
            lit += texture(shadowMap, around).r >= coordinate.z - frame.shadowParams.z ? 1.0 : 0.0;
        }
    }
    return lit / 9.0;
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
    vec4 base = texture(baseColorMap, uv) * material.baseColor;
    if (material.modes.x == 1u && base.a < material.params.w) {
        discard; // cut out
    }
    vec4 packedMaterial = texture(metallicRoughnessMap, uv);
    float metallic = clamp(material.params.x * packedMaterial.b, 0.0, 1.0);
    float roughness = clamp(material.params.y * packedMaterial.g, 0.045, 1.0); // a perfect mirror would need a perfect light to show
    float occlusion = 1.0 + material.params.z * (texture(occlusionMap, uv).r - 1.0);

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
    light += direct(N, V, -normalize(frame.lightDirection.xyz), frame.lightColor.rgb * sunVisibility(worldPosition, N), diffuseColor, F0, roughness);

    // Only the lights that reach this part of the picture: the list of the tile this pixel is in.
    uvec2 tile = min(uvec2(gl_FragCoord.xy * vec2(float(TILES_X), float(TILES_Y)) / vec2(frame.counts.yz)), uvec2(TILES_X - 1u, TILES_Y - 1u));
    uint listStart = (tile.y * TILES_X + tile.x) * (TILE_SLOTS / 16u);
    for (uint slot = 0u; slot < TILE_SLOTS; ++slot) {
        uvec4 word = frame.lightTiles[listStart + slot / 16u];
        uint i = (word[(slot / 4u) % 4u] >> ((slot % 4u) * 8u)) & 255u;
        if (i == 255u) break; // the end of a list that is not full
        vec3 toLight = frame.pointLights[i].positionRadius.xyz - worldPosition;
        float radius = frame.pointLights[i].positionRadius.w;
        float distance2 = dot(toLight, toLight);
        if (distance2 >= radius * radius) continue; // beyond its reach the light is nothing: skip the whole of the lighting for it
        float distance = sqrt(distance2);
        // Fades smoothly to nothing at the radius, and with the square of the distance before that.
        float ratio2 = distance2 / (radius * radius);
        float window = 1.0 - ratio2 * ratio2;
        float attenuation = window * window / (distance * distance + 1.0);
        light += direct(N, V, toLight / max(distance, 0.0001), frame.pointLights[i].colorIntensity.rgb * attenuation, diffuseColor, F0, roughness);
    }

    vec3 emitted = material.emissive.rgb * texture(emissiveMap, uv).rgb;
    outColor = vec4(light + emitted, material.modes.x == 2u ? base.a : 1.0);
}

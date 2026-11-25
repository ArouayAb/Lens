#version 450
#extension GL_GOOGLE_include_directive : require

#include "frame.glsl"

// The object's texture (set 1).
layout(set = 1, binding = 0) uniform sampler2D baseColor;

layout(location = 0) in vec3 worldNormal;
layout(location = 1) in vec2 uv;
layout(location = 2) in vec3 worldPosition;

layout(location = 0) out vec4 outColor;

void main() {
    vec3 normal = normalize(worldNormal);

    // Diffuse lighting: a surface is lit by how much it faces each light, plus the ambient light that reaches everything.
    vec3 light = frame.ambient.rgb;
    light += frame.lightColor.rgb * max(dot(normal, -normalize(frame.lightDirection.xyz)), 0.0);

    for (uint i = 0u; i < frame.counts.x; ++i) {
        vec3 toLight = frame.pointLights[i].positionRadius.xyz - worldPosition;
        float distance = length(toLight);
        float radius = frame.pointLights[i].positionRadius.w;
        // Fades smoothly to nothing at the radius (so lights can be skipped beyond it), and with the square of the distance before that.
        float window = clamp(1.0 - pow(distance / radius, 4.0), 0.0, 1.0);
        float attenuation = window * window / (distance * distance + 1.0);
        light += frame.pointLights[i].colorIntensity.rgb * attenuation * max(dot(normal, toLight / max(distance, 0.0001)), 0.0);
    }

    outColor = vec4(texture(baseColor, uv).rgb * light, 1.0);
}

#version 450

layout(set = 0, binding = 0) uniform FrameData {
    mat4 view;
    mat4 projection;
    vec4 lightDirection;
} frame;

// The object's texture (set 1).
layout(set = 1, binding = 0) uniform sampler2D baseColor;

layout(location = 0) in vec3 worldNormal;
layout(location = 1) in vec2 uv;

layout(location = 0) out vec4 outColor;

void main() {
    // Simple diffuse lighting: surfaces facing the light are bright, surfaces facing away fall back to ambient.
    vec3 normal = normalize(worldNormal);
    float diffuse = max(dot(normal, -normalize(frame.lightDirection.xyz)), 0.0);
    float light = 0.25 + 0.75 * diffuse;

    outColor = vec4(texture(baseColor, uv).rgb * light, 1.0);
}

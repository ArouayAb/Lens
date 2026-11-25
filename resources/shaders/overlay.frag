#version 450

layout(set = 0, binding = 0) uniform sampler2D atlas; // the font: white pixels, alpha is the shape of each letter

layout(location = 0) in vec2 uv;
layout(location = 1) in vec4 color;

layout(location = 0) out vec4 outColor;

void main() {
    vec4 texel = texture(atlas, uv);
    // Colours are written as ordinary (sRGB) values; the target converts linear light to sRGB when it stores, so go to linear first.
    vec3 linear = pow(color.rgb, vec3(2.2));
    outColor = vec4(linear * texel.rgb, color.a * texel.a);
}

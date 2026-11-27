#version 450

layout(location = 0) in vec4 color;

layout(location = 0) out vec4 outColor;

void main() {
    // Colours are written as they look (sRGB); the target converts linear light to sRGB when it stores, so go to linear first.
    outColor = vec4(pow(color.rgb, vec3(2.2)), color.a);
}

#version 450

// Copies an image into another of the same size: the picture of this frame becomes the history that the next frame blends with.

layout(set = 0, binding = 0) uniform sampler2D source;

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 outColor;

void main() {
    outColor = texture(source, uv);
}

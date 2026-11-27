#version 450

// The developer overlay: flat 2D shapes and text, positioned in pixels (origin at the top left of the picture).

layout(push_constant) uniform Push {
    vec2 screenSize; // the size of the picture in pixels
} push;

layout(location = 0) in vec2 inPosition; // pixels
layout(location = 1) in vec2 inUv;
layout(location = 2) in vec4 inColor;    // 0..1 per channel

layout(location = 0) out vec2 uv;
layout(location = 1) out vec4 color;

void main() {
    // Pixels -> clip space (-1..1). Vulkan's clip space has Y pointing down, like pixel rows, so no flip is needed.
    gl_Position = vec4(inPosition / push.screenSize * 2.0 - 1.0, 0.0, 1.0);
    uv = inUv;
    color = inColor;
}

#version 450

// The normal (in camera space, length 1) and how far in front of the camera this point is. A depth of 0 is what the image is cleared to: nothing here.

layout(location = 0) in vec3 viewNormal;
layout(location = 1) in float viewDepth;
layout(location = 0) out vec4 outNormalDepth;

void main() {
    vec3 normal = normalize(viewNormal);
    if (!gl_FrontFacing) normal = -normal; // the back of a double-sided surface faces the other way
    outNormalDepth = vec4(normal, viewDepth);
}

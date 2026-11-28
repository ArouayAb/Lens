#version 450
#extension GL_GOOGLE_include_directive : require

// The depth, normals and velocity pass (aonormal.vert is the one without the velocity, for when nothing needs it): the opaque things again, with only their positions and normals, into small images of one sample a pixel. Must match the motion instance layout (see
// InstanceBuffers.hpp): the model matrix at the inputs 4 to 7 and the one of the last frame at 8 to 11. The velocity is worked out from where each point is in clip space now and where it was, both
// without the shift of temporal anti-aliasing, so a thing that stands still has none.
#include "frame.glsl"

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 4) in vec4 inModel0;
layout(location = 5) in vec4 inModel1;
layout(location = 6) in vec4 inModel2;
layout(location = 7) in vec4 inModel3;
layout(location = 8) in vec4 inPrevious0;
layout(location = 9) in vec4 inPrevious1;
layout(location = 10) in vec4 inPrevious2;
layout(location = 11) in vec4 inPrevious3;
layout(location = 12) in vec4 inFade; // the cross-fade between levels of detail (lodfade.glsl)

layout(location = 0) out vec3 viewNormal;
layout(location = 1) out float viewDepth;
layout(location = 2) out vec3 currentClip;  // x, y and w of the position now and of the position in the last frame: divided by w in the fragment shader, so the velocity is right in the middle of a triangle too
layout(location = 3) out vec3 previousClip;
layout(location = 4) out flat float fade;

void main() {
    fade = inFade.x;
    mat4 model = mat4(inModel0, inModel1, inModel2, inModel3);
    mat4 previousModel = mat4(inPrevious0, inPrevious1, inPrevious2, inPrevious3);
    vec4 view = frame.view * (model * vec4(inPosition, 1.0));
    gl_Position = frame.projection * view;
    viewNormal = mat3(frame.view) * (mat3(model) * inNormal);
    viewDepth = -view.z; // how far in front of the camera
    // Without the shift: the projection of the frame is moved by motionParams.xy in clip space (after the division), which is that times w before it.
    currentClip = vec3(gl_Position.xy - frame.motionParams.xy * gl_Position.w, gl_Position.w);
    vec4 before = frame.previousViewProjection * (previousModel * vec4(inPosition, 1.0));
    previousClip = vec3(before.xy, before.w);
}

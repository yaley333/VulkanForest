#version 460
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNrm;  // flow vector
layout(location = 2) in vec2 inUV;
layout(location = 3) in vec4 inData;

layout(location = 0) out vec3 vPos;
layout(location = 1) out vec2 vFlow;
layout(location = 2) out vec2 vUV;
layout(location = 3) out vec4 vData;

void main() {
    vPos = inPos;
    vFlow = inNrm.xz;
    vUV = inUV;
    vData = inData;
    gl_Position = F.viewProj * vec4(inPos, 1.0);
}

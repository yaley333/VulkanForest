#version 460
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

layout(location = 0) in vec3 vPos;
layout(location = 1) in vec3 vNrm;
layout(location = 2) in vec2 vUV;
layout(location = 3) in vec4 vData;
layout(location = 4) in vec4 vInst;

void main() {
    if (texture(uFoliage, vec3(vUV, vData.z)).a < 0.5) discard;
}

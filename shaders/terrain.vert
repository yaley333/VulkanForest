#version 460
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

layout(location = 0) in vec2 inGrid;   // [0,1]
layout(location = 1) in vec4 inNode;   // x0, z0, size, lod
layout(location = 2) in vec4 inMorph;  // morph start, morph end

layout(location = 0) out vec3 vPos;

const float N = 32.0;

void main() {
    vec2 g = round(inGrid * N);
    vec2 wp = inNode.xy + g / N * inNode.z;
    float h = terrainH(wp);
    float d = distance(vec3(wp.x, h, wp.y), F.camPos.xyz);
    float m = clamp((d - inMorph.x) / max(inMorph.y - inMorph.x, 1e-3), 0.0, 1.0);
    vec2 odd = mod(g, 2.0);
    wp -= odd * (inNode.z / N) * m;
    h = terrainH(wp);
    vPos = vec3(wp.x, h, wp.y);
    mat4 vp = pc.c.x < 0 ? F.viewProj : F.shadowMat[pc.c.x];
    gl_Position = vp * vec4(vPos, 1.0);
}

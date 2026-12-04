#version 460
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNrm;
layout(location = 2) in vec2 inUV;
layout(location = 3) in vec4 inData;
layout(location = 4) in vec4 iPosScale;
layout(location = 5) in vec4 iRot;  // cos, sin, tint, seed

layout(location = 0) out vec3 vPos;
layout(location = 1) out vec3 vNrm;
layout(location = 2) out vec2 vUV;
layout(location = 3) out vec4 vData;
layout(location = 4) out vec4 vInst;

void main() {
    float s = iPosScale.w;
    vec3 lp = inPos * s;
    float c = iRot.x, sn = iRot.y;
    vec3 p = vec3(c * lp.x + sn * lp.z, lp.y, -sn * lp.x + c * lp.z);
    vec3 n = vec3(c * inNrm.x + sn * inNrm.z, inNrm.y, -sn * inNrm.x + c * inNrm.z);
    if (inData.y >= 0.0) {
        float t = F.camPos.w;
        vec2 wd = F.wind.xy;
        float str = F.wind.z;
        float ph = iRot.w * 6.2831;
        float travel = dot(iPosScale.xz, wd) * 0.012;
        float gust = 0.55 + 0.45 * sin(t * 0.55 - travel * 3.0 + ph * 0.3) * sin(t * 0.21 - travel + ph);
        float hy = max(lp.y, 0.0);
        float bend = hy * hy * 0.0014 * str * gust;
        float osc = 0.7 + 0.3 * sin(t * 1.4 + ph - travel * 5.0);
        vec3 off = vec3(wd.x, 0.0, wd.y) * bend * osc;
        off += vec3(-wd.y, 0.0, wd.x) * bend * 0.25 * sin(t * 1.1 + ph * 2.0);
        float fl = inData.y;
        off += fl * str * (0.025 + 0.03 * gust) *
               vec3(sin(t * 6.1 + inPos.x * 2.7 + ph), sin(t * 7.3 + inPos.y * 2.1 + ph) * 0.6, sin(t * 5.7 + inPos.z * 2.9 + ph));
        p += off;
    }
    vPos = p + iPosScale.xyz;
    vNrm = n;
    vUV = inUV;
    vData = inData;
    vInst = vec4(iRot.z, iRot.w, iPosScale.w, 0.0);
    mat4 vp = pc.c.x < 0 ? F.viewProj : F.shadowMat[pc.c.x];
    gl_Position = vp * vec4(vPos, 1.0);
}

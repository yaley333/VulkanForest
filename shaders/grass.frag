#version 460
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

layout(location = 0) in vec3 vPos;
layout(location = 1) in vec3 vNrm;
layout(location = 2) in vec4 vInfo;
layout(location = 3) in vec3 vFlower;
layout(location = 0) out vec4 oColor;

void main() {
    float v = clamp(vInfo.x, 0.0, 1.0);
    vec3 N = normalize(vNrm);
    vec3 V = normalize(F.camPos.xyz - vPos);
    if (dot(N, V) < 0.0) N = -N;
    vec3 L = F.sunDir.xyz;

    vec3 rootC = vec3(0.012, 0.026, 0.005);
    vec3 tipC = mix(vec3(0.045, 0.10, 0.016), vec3(0.11, 0.15, 0.03), vInfo.y * vInfo.y);
    tipC = mix(tipC, vec3(0.24, 0.21, 0.09), vInfo.w);
    vec3 alb = mix(rootC, tipC, smoothstep(0.0, 0.9, v));
    if (vInfo.z > 0.5) alb = v > 0.86 ? vFlower : rootC * 1.6;

    float ao = mix(0.22, 1.0, pow(v, 0.75));
    float vd = viewDepthOf(vPos);
    float sh = shadowFast(vPos, vd);

    float ndl = dot(N, L);
    float wrap = max((ndl + 0.5) / 1.5, 0.0);
    float back = pow(max(dot(-V, L), 0.0), 4.0);
    float trans = (back * 0.9 + 0.1) * v;
    float sheen = pow(max(dot(reflect(-L, N), V), 0.0), 10.0) * 0.12 * v;
    vec3 direct = F.sunColor.rgb * sh * (alb * wrap + alb * vec3(1.2, 1.45, 0.5) * trans + vec3(sheen)) * ao;
    vec3 amb = ambientLight(N) * alb * ao;
    oColor = vec4(direct + amb, 1.0);
}

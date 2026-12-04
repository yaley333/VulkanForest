#version 460
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

layout(location = 0) in vec3 vPos;
layout(location = 1) in vec3 vNrm;
layout(location = 2) in vec2 vUV;
layout(location = 3) in vec4 vData;
layout(location = 4) in vec4 vInst;
layout(location = 0) out vec4 oColor;

void main() {
    vec4 tex = texture(uFoliage, vec3(vUV, vData.z));
    float a = tex.a;
    if (F.params.z > 1.5) {
        a = (a - 0.42) / max(fwidth(a), 1e-4) + 0.5;
        a = clamp(a, 0.0, 1.0);
        if (a < 0.01) discard;
    } else {
        if (a < 0.42) discard;
        a = 1.0;
    }
    vec3 tint = mix(vec3(0.85, 1.0, 0.82), vec3(1.15, 1.05, 0.72), vInst.x);
    vec3 alb = tex.rgb * tint * (0.85 + 0.3 * vData.w);

    vec3 N = normalize(vNrm);
    vec3 V = normalize(F.camPos.xyz - vPos);
    vec3 L = F.sunDir.xyz;
    float vd = viewDepthOf(vPos);
    float sh = getShadow(vPos + L * 0.25, N * 0.0, vd);
    float ao = vData.x;

    float ndl = dot(N, L);
    float wrap = max((ndl + 0.45) / 1.45, 0.0);
    float back = pow(max(dot(-V, L), 0.0), 3.0);
    float trans = (back * 0.9 + 0.2) * smoothstep(-0.6, 0.4, -ndl + 0.3);
    vec3 transCol = alb * vec3(1.25, 1.45, 0.55);
    vec3 H = normalize(L + V);
    float specv = pow(max(dot(N, H), 0.0), 24.0) * 0.08;

    vec3 direct = F.sunColor.rgb * sh * (alb * wrap + transCol * trans * 0.65 + vec3(specv)) * mix(ao, 1.0, 0.25);
    vec3 amb = ambientLight(N) * alb * (ao * 0.9 + 0.1);
    oColor = vec4(direct + amb, a);
}

#version 460
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

layout(location = 0) in vec2 vNdc;
layout(location = 0) out vec4 oColor;

vec3 aces(vec3 x) {
    const float a = 2.51, b = 0.03, c = 2.43, d = 0.59, e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}
float ign(vec2 p) { return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715)))); }

float volumetric(vec3 ro, vec3 rd, float dist) {
    float maxD = min(dist, 160.0);
    const int STEPS = 12;
    float ds = maxD / float(STEPS);
    float j = ign(gl_FragCoord.xy + vec2(F.gradeTint.w * 5.588, F.gradeTint.w * 3.31));
    float cosf = dot(rd, F.camFwd.xyz);
    float acc = 0.0, od = 0.0;
    for (int i = 0; i < STEPS; ++i) {
        float t = (float(i) + j) * ds;
        vec3 p = ro + rd * t;
        float dens = fogDensityAt(p.y) + 0.0012;
        float sh = shadowSimple(p, t * cosf);
        acc += sh * dens * exp(-od) * ds;
        od += dens * ds;
    }
    return acc;
}

void main() {
    ivec2 pix = ivec2(gl_FragCoord.xy);
    vec3 col = texelFetch(uHdr, pix, 0).rgb;
    float z = texelFetch(uDepth, pix, 0).r;
    vec4 wpN = F.invViewProj * vec4(vNdc, 1.0, 1.0);
    vec3 ro = F.camPos.xyz;
    vec3 rd = normalize(wpN.xyz / wpN.w - ro);
    float dist;
    if (z <= 0.0) dist = 6000.0;
    else {
        vec4 wp = F.invViewProj * vec4(vNdc, z, 1.0);
        dist = length(wp.xyz / wp.w - ro);
    }
    float T;
    col = applyFog(col, ro, rd, dist, T);
    if (F.fog2P.w > 0.5 && F.fog2P.z > 0.0) {
        float mu = dot(rd, F.sunDir.xyz);
        float v = volumetric(ro, rd, z <= 0.0 ? 160.0 : dist);
        col += F.sunColor.rgb * (hgPhase(mu, 0.72) * 2.0 + 0.08) * v * F.fog2P.z;
    }

    col *= F.grade.x;
    col = aces(col);
    float lum = dot(col, vec3(0.2126, 0.7152, 0.0722));
    col = mix(vec3(lum), col, F.grade.y);
    col = 0.18 * pow(max(col, vec3(0.0)) / 0.18, vec3(F.grade.z));
    col *= F.gradeTint.rgb;
    float vig = smoothstep(1.45, 0.35, length(vNdc * vec2(1.0, 0.85)));
    col *= mix(1.0, vig, F.grade.w);
    col = clamp(col, 0.0, 1.0);
    // dither in display (sRGB) space to hide banding in smooth fog/sky gradients
    vec3 s = pow(col, vec3(1.0 / 2.2));
    s += (ign(gl_FragCoord.xy + F.gradeTint.w * 1.618) - 0.5) / 255.0;
    col = pow(max(s, vec3(0.0)), vec3(2.2));
    oColor = vec4(col, 1.0);
}

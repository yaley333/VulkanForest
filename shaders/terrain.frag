#version 460
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

layout(location = 0) in vec3 vPos;
layout(location = 0) out vec4 oColor;

vec3 strataColor(float y, float n) {
    float band = y * 0.06 + n * 2.4;
    float s1 = texture(uNoise, vec2(band * 0.031, 0.37)).g;
    float s2 = texture(uNoise, vec2(band * 0.113, 0.71)).r;
    vec3 c1 = vec3(0.24, 0.18, 0.135);
    vec3 c2 = vec3(0.31, 0.29, 0.26);
    vec3 c3 = vec3(0.20, 0.13, 0.095);
    vec3 c = mix(c1, c2, smoothstep(0.25, 0.75, s1) * 0.7);
    c = mix(c, c3, smoothstep(0.55, 0.8, s2) * 0.35);
    return c;
}

void main() {
    vec3 P = vPos;
    vec2 xz = P.xz;
    vec3 Ng = terrainN(xz);
    vec4 sp = texture(uSplat, worldUV(xz));
    float wd = sp.r * 40.0 - 4.0;
    float bare = sp.g, forest = sp.b;
    float canyonRock = smoothstep(0.52, 0.8, sp.a);
    float dist = length(F.camPos.xyz - P);

    vec4 nA = texture(uNoise, xz * (1.0 / 41.0));
    vec4 nB = texture(uNoise, xz * (1.0 / 9.7));
    vec4 nC = texture(uNoise, xz * (1.0 / 233.0));
    vec4 nD = texture(uNoise, xz * (1.0 / 2.3));

    vec3 bw = pow(abs(Ng), vec3(4.0));
    bw /= dot(bw, vec3(1.0));
    vec4 rn = texture(uNoise, P.zy / 7.0) * bw.x + texture(uNoise, P.xz / 7.0) * bw.y + texture(uNoise, P.xy / 7.0) * bw.z;
    vec4 rf = texture(uNoise, P.zy / 1.9) * bw.x + texture(uNoise, P.xz / 1.9) * bw.y + texture(uNoise, P.xy / 1.9) * bw.z;
    float slope = 1.0 - Ng.y;

    // layers
    vec3 grass = mix(vec3(0.032, 0.062, 0.013), vec3(0.065, 0.09, 0.022), nA.r);
    grass = mix(grass, vec3(0.11, 0.10, 0.045), smoothstep(0.55, 0.85, nC.g) * 0.5);
    grass *= 0.8 + 0.35 * nB.g;
    vec3 ffloor = mix(vec3(0.06, 0.045, 0.03), vec3(0.10, 0.08, 0.05), nB.r);
    ffloor = mix(ffloor, vec3(0.05, 0.07, 0.025), smoothstep(0.4, 0.7, nA.a) * 0.7);
    vec3 dirt = mix(vec3(0.17, 0.13, 0.095), vec3(0.25, 0.20, 0.145), nB.a) * (0.85 + 0.3 * nD.r);
    vec3 gravel = mix(vec3(0.13, 0.12, 0.105), vec3(0.24, 0.22, 0.19), nD.b) * (0.75 + 0.5 * nD.g);
    vec3 rock = strataColor(P.y, rn.r) * (0.7 + 0.55 * rf.g);
    rock = mix(rock, rock * vec3(0.75, 0.85, 0.7), smoothstep(0.6, 0.8, rf.b) * 0.5);

    vec3 col = grass;
    col = mix(col, ffloor, smoothstep(0.25, 0.65, forest));
    float shoreW = 1.0 - smoothstep(0.0, 0.8 + nB.b * 1.8, wd + (nA.g - 0.5) * 1.5);
    col = mix(col, gravel, shoreW);
    col = mix(col, dirt, smoothstep(0.15, 0.7, bare + (nB.g - 0.5) * 0.3));
    float rockW = smoothstep(0.30, 0.44, slope + (nB.b - 0.5) * 0.16);
    rockW = max(rockW, canyonRock * smoothstep(0.35, 0.6, canyonRock + (nA.b - 0.5) * 0.5));
    rockW = max(rockW, smoothstep(560.0, 700.0, P.y + nC.r * 120.0) * smoothstep(0.08, 0.2, slope + nA.g * 0.1));
    col = mix(col, rock, rockW);
    // moss on rock shelves
    col = mix(col, vec3(0.05, 0.075, 0.025), rockW * smoothstep(0.86, 0.95, Ng.y) * 0.6);

    // distant forest canopy beyond vegetation range
    float farCanopy = smoothstep(500.0, 1600.0, dist) * smoothstep(0.35, 0.6, forest) * (1.0 - rockW);
    vec3 canopyCol = mix(vec3(0.028, 0.05, 0.018), vec3(0.05, 0.075, 0.026), nC.r) * (0.75 + 0.5 * nA.g);
    col = mix(col, canopyCol, farCanopy * (0.85 - 0.15 * nB.r));

    // wet / underwater
    float wet = 1.0 - smoothstep(-0.4, 1.2, wd);
    col *= mix(1.0, 0.5, wet);

    vec3 N = normalize(Ng + (vec3(rf.b, 0.0, rf.a) - 0.5) * 0.7 * rockW + (vec3(nD.r, 0.0, nD.g) - 0.5) * 0.15 * (1.0 - rockW));
    vec3 V = normalize(F.camPos.xyz - P);
    float vd = viewDepthOf(P);
    float sh = getShadow(P, Ng, vd);
    float ao = mix(1.0, 0.45, smoothstep(0.3, 0.8, forest) * (1.0 - rockW) * (1.0 - farCanopy));
    ao *= mix(1.0, 0.75, (1.0 - rf.r) * rockW);
    vec3 c = litSurface(col, N, V, sh, ao, mix(0.9, 0.35, wet), mix(1.0, 2.0, wet));
    oColor = vec4(c, 1.0);
}

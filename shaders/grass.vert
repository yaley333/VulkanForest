#version 460
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

// pc.a = (tile x0, tile z0, tile size, blade count), pc.b = (width scale, max distance, height scale, 0)

layout(location = 0) out vec3 vPos;
layout(location = 1) out vec3 vNrm;
layout(location = 2) out vec4 vInfo;  // x height fraction, y colour var, z flower, w dryness
layout(location = 3) out vec3 vFlower;

const int ROWS[15] = int[](0, 0, 1, 0, 1, 1, 1, 1, 2, 1, 2, 2, 2, 2, 3);
const float SIDES[15] = float[](-1., 1., -1., 1., 1., -1., -1., 1., -1., 1., 1., -1., -1., 1., 0.);

void main() {
    int id = gl_InstanceIndex;
    int vid = gl_VertexIndex;
    float fid = float(id);
    vec2 seed = hash22(pc.a.xy * 0.0131 + 0.5);
    vec2 f = fract(seed + fid * vec2(0.7548776662, 0.5698402910));
    vec2 xz = pc.a.xy + f * pc.a.z;
    float r1 = hash12(xz * 17.31), r2 = hash12(xz * 9.71 + 3.3), r3 = hash12(xz * 5.13 + 7.7), r4 = hash12(xz * 13.7 + 1.1);

    vec4 sp = textureLod(uSplat, worldUV(xz), 0.0);
    float wd = sp.r * 40.0 - 4.0;
    vec3 tn = terrainN(xz);
    float density = (1.0 - smoothstep(0.08, 0.45, sp.g)) * smoothstep(0.2, 1.0, wd) * smoothstep(0.62, 0.78, tn.y) *
                    mix(1.0, 0.3, smoothstep(0.3, 0.8, sp.b)) * (1.0 - smoothstep(0.55, 0.75, sp.a));
    float y = terrainH(xz);
    vec3 base = vec3(xz.x, y, xz.y);
    float d = distance(base, F.camPos.xyz);
    float maxD = pc.b.y;
    float countFade = 1.0 - smoothstep(0.7, 1.0, fid / max(pc.a.w, 1.0));
    float distFade = 1.0 - smoothstep(maxD * 0.6, maxD, d);
    float patchN = textureLod(uNoise, xz / 23.0, 0.0).r;
    float patchB = textureLod(uNoise, xz / 97.0 + 0.3, 0.0).g;
    float hgt = mix(0.3, 1.0, r2) * mix(0.5, 1.25, patchN) * mix(0.55, 1.0, smoothstep(0.0, 0.6, wd)) * pc.b.z;
    hgt *= mix(1.0, 0.6, sp.b);
    hgt *= countFade * distFade;
    if (r1 > density || hgt < 0.02) {
        gl_Position = vec4(0.0, 0.0, -2.0, 1.0);
        return;
    }
    float flowers = sp.a < 0.5 ? sp.a * 2.0 : 0.0;
    bool isFlower = hash12(xz * 3.7 + 9.1) < flowers * 0.03 + 0.0015;

    int row = ROWS[vid];
    float side = SIDES[vid];
    float v = float(row) / 3.0;
    if (isFlower) v = row == 1 ? 0.45 : (row == 2 ? 0.9 : v);
    float ang = r3 * 6.2831;
    vec2 facing = vec2(cos(ang), sin(ang));
    vec2 wdir = vec2(-facing.y, facing.x);
    float width = mix(0.014, 0.034, r4) * pc.b.x;
    if (isFlower) {
        hgt = max(hgt, 0.35) * 1.05;
        width *= 0.5;
    }

    float t = F.camPos.w;
    float lean = 0.12 + 0.4 * r4;
    float wave = sin(t * 1.9 - dot(xz, F.wind.xy) * 0.3 + r1 * 0.9) * 0.5 + 0.5;
    float gust = textureLod(uNoise, (xz - F.wind.xy * t * 5.0) / 70.0, 0.0).g;
    float windAmt = F.wind.z * (0.2 + 0.6 * wave) * (0.3 + 1.3 * gust * gust);
    vec2 bendVec = facing * lean + F.wind.xy * windAmt;
    float bendAmt = clamp(length(bendVec), 0.0, 1.2);
    vec2 bendDir = bendVec / max(length(bendVec), 1e-4);

    vec3 pos = base;
    pos.xz += bendDir * bendAmt * v * v * hgt * 0.85;
    pos.y += hgt * v * (1.0 - 0.32 * bendAmt * bendAmt * v);
    float w = width * (1.0 - v * 0.8);
    if (isFlower && row == 2) w = 0.022;
    if (row == 3) w = 0.0;
    pos.xz += wdir * side * w;

    vec3 tang = normalize(vec3(bendDir.x * bendAmt * 1.7 * v, 1.0 - 0.64 * bendAmt * bendAmt * v, bendDir.y * bendAmt * 1.7 * v));
    vec3 wd3 = vec3(wdir.x, 0.0, wdir.y);
    vec3 nrm = normalize(cross(wd3, tang));
    nrm = normalize(nrm + wd3 * side * 0.4 + vec3(0.0, 0.25, 0.0));

    vPos = pos;
    vNrm = nrm;
    float dry = smoothstep(0.62, 0.8, patchB) * step(0.55, r2) * 0.8 + step(0.93, r1 / max(density, 1e-3)) * 0.4;
    vInfo = vec4(v, r2, isFlower ? 1.0 : 0.0, clamp(dry, 0.0, 1.0));
    float fc = hash12(xz * 2.3 + 1.7);
    vFlower = fc < 0.6 ? vec3(0.85, 0.66, 0.06) : (fc < 0.88 ? vec3(0.85, 0.85, 0.8) : vec3(0.45, 0.25, 0.65));
    gl_Position = F.viewProj * vec4(pos, 1.0);
}

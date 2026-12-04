#version 460
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

layout(location = 0) in vec3 vPos;
layout(location = 1) in vec3 vNrm;
layout(location = 2) in vec2 vUV;
layout(location = 3) in vec4 vData;
layout(location = 4) in vec4 vInst;
layout(location = 0) out vec4 oColor;

vec4 tri(vec3 p, vec3 n, float scale) {
    vec3 w = pow(abs(n), vec3(4.0));
    w /= dot(w, vec3(1.0));
    return texture(uNoise, p.zy * scale) * w.x + texture(uNoise, p.xz * scale) * w.y + texture(uNoise, p.xy * scale) * w.z;
}

float h1(float x) { return fract(sin(x * 127.1) * 43758.5453); }

void main() {
    int mat = int(vData.z + 0.5);
    vec3 N = normalize(vNrm);
    vec3 V = normalize(F.camPos.xyz - vPos);
    vec3 alb = vec3(0.5);
    float rough = 0.85, spec = 1.0, ao = vData.x;
    vec3 emis = vec3(0.0);
    vec2 uv = vUV;

    if (mat == 0) {  // bark
        float n1 = texture(uNoise, vec2(uv.x * 0.9, uv.y * 0.12) + vInst.y).g;
        float n2 = texture(uNoise, uv * 0.35 + vInst.y * 3.0).r;
        float ridges = smoothstep(0.35, 0.7, n1);
        alb = mix(vec3(0.05, 0.04, 0.032), vec3(0.17, 0.15, 0.13), ridges) * (0.75 + 0.5 * n2);
        float moss = smoothstep(0.55, 0.8, n2 + N.y * 0.2) * (1.0 - smoothstep(0.5, 4.0, uv.y));
        alb = mix(alb, vec3(0.06, 0.09, 0.025), moss * 0.7);
        ao *= 0.55 + 0.45 * ridges;
        N = normalize(N + (n1 - 0.5) * 0.4 * normalize(cross(N, vec3(0.0, 1.0, 0.0)) + 1e-4));
    } else if (mat == 1) {  // rock
        vec4 t1 = tri(vPos, N, 0.3);
        vec4 t2 = tri(vPos, N, 1.4);
        alb = mix(vec3(0.20, 0.19, 0.175), vec3(0.36, 0.345, 0.32), t1.r) * (0.7 + 0.55 * t2.g);
        alb *= mix(vec3(1.0), vec3(1.08, 1.0, 0.9), vInst.x);
        alb = mix(alb, vec3(0.42, 0.41, 0.33), smoothstep(0.72, 0.8, t2.b) * 0.5);
        float moss = smoothstep(0.5, 0.85, N.y + (t1.g - 0.5) * 0.7);
        alb = mix(alb, vec3(0.05, 0.08, 0.025), moss * 0.85);
        N = normalize(N + (t2.rgb - 0.5) * 0.45);
        ao *= 0.6 + 0.4 * t2.r;
    } else if (mat == 2) {  // logs: uv.x along, uv.y around
        float g = texture(uNoise, vec2(uv.x * 0.06, uv.y * 1.6) + vData.w).g;
        float g2 = texture(uNoise, vec2(uv.x * 0.4, uv.y * 4.0) + vData.w).a;
        alb = mix(vec3(0.16, 0.12, 0.085), vec3(0.30, 0.25, 0.19), g) * (0.85 + 0.3 * g2);
        alb = mix(alb, vec3(0.27, 0.26, 0.24), 0.25);
        rough = 0.8;
    } else if (mat == 6 || mat == 8) {  // planks / dark wood
        float id = floor(uv.y / 0.22);
        float seam = smoothstep(0.0, 0.03, fract(uv.y / 0.22)) * smoothstep(1.0, 0.97, fract(uv.y / 0.22));
        float g = texture(uNoise, vec2(uv.x * 0.05 + h1(id), uv.y * 2.0)).g;
        alb = mix(vec3(0.17, 0.13, 0.09), vec3(0.31, 0.25, 0.18), g) * (0.8 + 0.35 * h1(id + vData.w * 10.0));
        if (mat == 6) alb = mix(alb, vec3(0.28, 0.27, 0.25), 0.3);
        if (mat == 8) alb *= vec3(0.45, 0.38, 0.33);
        ao *= mix(0.55, 1.0, seam);
    } else if (mat == 3) {  // stone blocks
        float row = floor(uv.y / 0.36);
        float off = h1(row) * 0.6;
        float colI = floor((uv.x + off) / 0.62);
        vec2 f = vec2(fract((uv.x + off) / 0.62), fract(uv.y / 0.36));
        float mortar = smoothstep(0.0, 0.05, f.x) * smoothstep(1.0, 0.95, f.x) * smoothstep(0.0, 0.08, f.y) * smoothstep(1.0, 0.92, f.y);
        vec4 t = tri(vPos, N, 0.9);
        float bv = h1(row * 7.0 + colI + vData.w * 13.0);
        alb = mix(vec3(0.24, 0.23, 0.21), vec3(0.40, 0.38, 0.34), bv) * (0.75 + 0.45 * t.g);
        alb = mix(vec3(0.17, 0.16, 0.14), alb, mortar);
        float moss = smoothstep(0.5, 0.8, t.r + N.y * 0.3);
        alb = mix(alb, vec3(0.06, 0.08, 0.03), moss * 0.6);
        ao *= mix(0.5, 1.0, mortar);
    } else if (mat == 4) {  // roof shingles
        float row = floor(uv.y / 0.2);
        float x = uv.x + h1(row) * 0.3;
        vec2 f = vec2(fract(x / 0.3), fract(uv.y / 0.2));
        float edge = smoothstep(0.0, 0.06, f.x) * smoothstep(1.0, 0.94, f.x) * smoothstep(0.0, 0.25, f.y);
        float bv = h1(row * 3.1 + floor(x / 0.3));
        vec4 t = texture(uNoise, uv * 0.25);
        alb = mix(vec3(0.07, 0.06, 0.055), vec3(0.15, 0.13, 0.11), bv) * (0.8 + 0.4 * t.g);
        alb = mix(alb, vec3(0.06, 0.09, 0.03), smoothstep(0.55, 0.8, t.r) * 0.7);
        ao *= mix(0.45, 1.0, edge);
    } else if (mat == 5) {  // galvanised steel
        vec4 t = tri(vPos, N, 0.8);
        alb = vec3(0.24, 0.25, 0.26) * (0.85 + 0.25 * t.g);
        alb = mix(alb, vec3(0.25, 0.14, 0.08), smoothstep(0.7, 0.85, t.b) * 0.5);
        rough = 0.45;
        spec = 2.5;
    } else if (mat == 7) {  // glass
        alb = vec3(0.02, 0.025, 0.03);
        rough = 0.08;
        spec = 3.0;
        float fr = 0.04 + 0.96 * pow(1.0 - max(dot(N, V), 0.0), 5.0);
        emis = skyColor(reflect(-V, N)) * (0.15 + fr * 0.6);
        emis += vec3(1.0, 0.55, 0.25) * F.params.w * 1.4;
    } else if (mat == 9) {  // cable / rope
        alb = vec3(0.05, 0.05, 0.05);
        rough = 0.5;
        spec = 1.5;
    }

    float vd = viewDepthOf(vPos);
    float sh = getShadow(vPos, normalize(vNrm), vd);
    vec3 c = litSurface(alb, N, V, sh, ao, rough, spec) + emis;
    oColor = vec4(c, 1.0);
}

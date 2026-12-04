#ifndef COMMON_GLSL
#define COMMON_GLSL

layout(set = 0, binding = 0) uniform FrameUBO {
    mat4 viewProj;
    mat4 view;
    mat4 invViewProj;
    mat4 shadowMat[3];
    vec4 cascadeSplits;  // xyz split view depth, w = 1/shadowRes
    vec4 camPos;         // xyz, w = time
    vec4 camFwd;         // xyz forward
    vec4 sunDir;         // xyz to sun
    vec4 sunColor;       // rgb * intensity
    vec4 skyZenith;
    vec4 skyHorizon;
    vec4 groundColor;
    vec4 ambient;        // rgb sky light colour, w intensity
    vec4 fog1;           // rgb colour, w density
    vec4 fog1P;          // x falloff, y base height, z mie g, w sun inscatter
    vec4 fog2;           // valley mist: rgb, w density
    vec4 fog2P;          // x falloff, y base height, z volumetric strength, w volumetric enabled
    vec4 wind;           // xy dir, z strength, w gustiness
    vec4 world;          // x size, y hMin, z hRange, w heightmap res
    vec4 screen;         // w, h, 1/w, 1/h
    vec4 clouds;         // x coverage, y softness, z speed, w height
    vec4 grade;          // x exposure, y saturation, z contrast, w vignette
    vec4 gradeTint;      // rgb tint, w frame index
    vec4 params;         // x near, y grass distance, z msaa samples, w window glow
    vec4 cascadeRadius;  // world-space radius per cascade
} F;

layout(set = 0, binding = 1) uniform sampler2D uHeight;
layout(set = 0, binding = 2) uniform sampler2D uSplat;
layout(set = 0, binding = 3) uniform sampler2D uNoise;
layout(set = 0, binding = 4) uniform sampler2DArrayShadow uShadow;
layout(set = 0, binding = 5) uniform sampler2DArray uFoliage;
layout(set = 0, binding = 6) uniform sampler2D uSceneColor;
layout(set = 0, binding = 7) uniform sampler2D uSceneDepth;
layout(set = 0, binding = 8) uniform sampler2D uHdr;
layout(set = 0, binding = 9) uniform sampler2D uDepth;

layout(push_constant) uniform PC {
    vec4 a;
    vec4 b;
    ivec4 c;  // x = shadow cascade (-1 for main view)
} pc;

const float PI = 3.14159265;

vec2 worldUV(vec2 xz) { return xz / F.world.x + 0.5; }
float terrainH(vec2 xz) { return textureLod(uHeight, worldUV(xz), 0.0).r * F.world.z + F.world.y; }
vec3 terrainN(vec2 xz) {
    float e = F.world.x / F.world.w;
    float l = terrainH(xz - vec2(e, 0.0)), r = terrainH(xz + vec2(e, 0.0));
    float d = terrainH(xz - vec2(0.0, e)), u = terrainH(xz + vec2(0.0, e));
    return normalize(vec3(l - r, 2.0 * e, d - u));
}

float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}
vec2 hash22(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.xx + p3.yz) * p3.zy);
}

float hgPhase(float mu, float g) {
    float g2 = g * g;
    return (1.0 - g2) / (4.0 * PI * pow(max(1.0 + g2 - 2.0 * g * mu, 1e-4), 1.5));
}

vec3 skyColor(vec3 d) {
    float y = d.y;
    float t = pow(clamp(y, 0.0, 1.0), 0.5);
    vec3 c = mix(F.skyHorizon.rgb, F.skyZenith.rgb, t);
    float below = clamp(-y * 4.0, 0.0, 1.0);
    c = mix(c, F.skyHorizon.rgb * 0.85 + F.groundColor.rgb * 0.15, below);
    float mu = dot(d, F.sunDir.xyz);
    float horizonGlow = exp(-abs(y) * 5.0);
    c += F.sunColor.rgb * (hgPhase(mu, 0.78) * 0.05 + hgPhase(mu, 0.35) * 0.08 * horizonGlow);
    return c;
}

// ---------------- fog ----------------
float layerOD(float a, float b, float base, vec3 ro, vec3 rd, float dist) {
    float h0 = ro.y - base;
    float h1 = h0 + rd.y * dist;
    float e0 = exp(-clamp(b * h0, -30.0, 40.0));
    float dy = rd.y * dist * b;
    if (abs(dy) < 1e-3) return a * dist * e0;
    float e1 = exp(-clamp(b * h1, -30.0, 40.0));
    return a * dist * (e0 - e1) / dy;
}

vec3 applyFog(vec3 col, vec3 ro, vec3 rd, float dist, out float trans) {
    float od1 = layerOD(F.fog1.w, F.fog1P.x, F.fog1P.y, ro, rd, dist);
    float od2 = layerOD(F.fog2.w, F.fog2P.x, F.fog2P.y, ro, rd, dist);
    float od = od1 + od2;
    float T = exp(-od);
    float mu = dot(rd, F.sunDir.xyz);
    vec3 fogCol = (F.fog1.rgb * od1 + F.fog2.rgb * od2) / max(od, 1e-6);
    vec3 inscatter = fogCol + F.sunColor.rgb * hgPhase(mu, F.fog1P.z) * F.fog1P.w;
    trans = T;
    return col * T + inscatter * (1.0 - T);
}

float fogDensityAt(float y) {
    return F.fog1.w * exp(-clamp(F.fog1P.x * (y - F.fog1P.y), -30.0, 40.0)) +
           F.fog2.w * exp(-clamp(F.fog2P.x * (y - F.fog2P.y), -30.0, 40.0));
}

// ---------------- shadows ----------------
float getShadow(vec3 P, vec3 N, float viewDepth) {
    if (viewDepth > F.cascadeSplits.z) return 1.0;
    int c = viewDepth < F.cascadeSplits.x ? 0 : (viewDepth < F.cascadeSplits.y ? 1 : 2);
    float texelWorld = 2.0 * F.cascadeRadius[c] * F.cascadeSplits.w;
    vec3 offP = P + N * texelWorld * 1.5;
    vec4 s = F.shadowMat[c] * vec4(offP, 1.0);
    vec3 sc = s.xyz / s.w;
    vec2 uv = sc.xy * 0.5 + 0.5;
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0))) || sc.z > 1.0) return 1.0;
    float texel = F.cascadeSplits.w;
    float z = sc.z - 0.00015;
    float sum = 0.0;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x) sum += texture(uShadow, vec4(uv + vec2(x, y) * texel * 1.2, float(c), z));
    float sh = sum / 9.0;
    float fade = smoothstep(F.cascadeSplits.z * 0.8, F.cascadeSplits.z, viewDepth);
    return mix(sh, 1.0, fade);
}

float shadowFast(vec3 P, float viewDepth) {
    if (viewDepth > F.cascadeSplits.z) return 1.0;
    int c = viewDepth < F.cascadeSplits.x ? 0 : (viewDepth < F.cascadeSplits.y ? 1 : 2);
    vec4 s = F.shadowMat[c] * vec4(P + vec3(0.0, 2.0 * F.cascadeRadius[c] * F.cascadeSplits.w, 0.0), 1.0);
    vec3 sc = s.xyz / s.w;
    vec2 uv = sc.xy * 0.5 + 0.5;
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0))) || sc.z > 1.0) return 1.0;
    float t = F.cascadeSplits.w * 0.9, z = sc.z - 0.00015;
    float sh = texture(uShadow, vec4(uv + vec2(-t, -t * 0.4), float(c), z)) + texture(uShadow, vec4(uv + vec2(t, t * 0.4), float(c), z))
             + texture(uShadow, vec4(uv + vec2(t * 0.4, -t), float(c), z)) + texture(uShadow, vec4(uv + vec2(-t * 0.4, t), float(c), z));
    return mix(sh * 0.25, 1.0, smoothstep(F.cascadeSplits.z * 0.8, F.cascadeSplits.z, viewDepth));
}

float shadowSimple(vec3 P, float viewDepth) {
    if (viewDepth > F.cascadeSplits.z) return 1.0;
    int c = viewDepth < F.cascadeSplits.x ? 0 : (viewDepth < F.cascadeSplits.y ? 1 : 2);
    vec4 s = F.shadowMat[c] * vec4(P, 1.0);
    vec3 sc = s.xyz / s.w;
    vec2 uv = sc.xy * 0.5 + 0.5;
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0))) || sc.z > 1.0) return 1.0;
    return texture(uShadow, vec4(uv, float(c), sc.z - 0.0003));
}

// ---------------- lighting ----------------
vec3 ambientLight(vec3 N) {
    float up = N.y * 0.5 + 0.5;
    return mix(F.groundColor.rgb, F.ambient.rgb, up) * F.ambient.w;
}

vec3 litSurface(vec3 albedo, vec3 N, vec3 V, float shadow, float ao, float rough, float specK) {
    vec3 L = F.sunDir.xyz;
    float ndl = max(dot(N, L), 0.0);
    vec3 H = normalize(L + V);
    float ndh = max(dot(N, H), 0.0);
    float a = rough * rough;
    float a2 = a * a;
    float dd = ndh * ndh * (a2 - 1.0) + 1.0;
    float D = a2 / (PI * dd * dd);
    float fr = 0.04 + 0.96 * pow(1.0 - max(dot(V, H), 0.0), 5.0);
    float spec = D * fr * 0.25 * specK;
    vec3 direct = F.sunColor.rgb * ndl * shadow * (albedo + vec3(spec));
    vec3 amb = ambientLight(N) * albedo * ao;
    return direct * mix(1.0, ao, 0.35) + amb;
}

float viewDepthOf(vec3 P) { return dot(P - F.camPos.xyz, F.camFwd.xyz); }

#endif

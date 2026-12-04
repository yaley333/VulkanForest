#version 460
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

layout(location = 0) in vec2 vNdc;
layout(location = 0) out vec4 oColor;

float cloudDens(vec2 p) {
    vec2 w = F.wind.xy * F.camPos.w * F.clouds.z;
    vec2 q = (p + w) / 26000.0;
    float b = texture(uNoise, q * 1.3 + 0.5).b;
    float n = texture(uNoise, q).r * 0.45 + b * 0.35 + texture(uNoise, q * 3.1 + 0.31).g * 0.13 + texture(uNoise, q * 9.7 + 0.77).a * 0.07;
    float cov = F.clouds.x;
    float lo = 1.0 - cov - F.clouds.y * 0.5;
    return smoothstep(lo, lo + F.clouds.y, n * 0.95);
}

void main() {
    vec4 wp = F.invViewProj * vec4(vNdc, 1.0, 1.0);
    vec3 dir = normalize(wp.xyz / wp.w - F.camPos.xyz);
    vec3 col = skyColor(dir);
    float mu = dot(dir, F.sunDir.xyz);
    float disk = smoothstep(0.99975, 0.9999, mu);
    float cloudBlock = 1.0;
    if (dir.y > 0.0) {
        float hgt = F.clouds.w - F.camPos.y;
        float t = hgt / max(dir.y, 0.02);
        vec2 cp = F.camPos.xz + dir.xz * t;
        float d = cloudDens(cp);
        vec2 sunOff = F.sunDir.xz / max(F.sunDir.y, 0.15) * 350.0;
        float dl = cloudDens(cp + sunOff);
        float light = exp(-dl * 2.2);
        vec3 amb = F.ambient.rgb * F.ambient.w;
        vec3 cLit = F.sunColor.rgb * 0.32 * (0.35 + 0.65 * light) + amb * 0.95;
        vec3 cDark = amb * 0.62 + F.skyHorizon.rgb * 0.1;
        vec3 cc = mix(cDark, cLit, light * (1.0 - d * 0.45));
        cc += F.sunColor.rgb * hgPhase(mu, 0.6) * 0.35 * (1.0 - d) * light;
        float fade = smoothstep(0.0, 0.1, dir.y);
        cc = mix(cc, skyColor(dir), 1.0 - exp(-t / 45000.0));
        float a = d * fade;
        col = mix(col, cc, a);
        cloudBlock = 1.0 - a;
    } else {
        cloudBlock = 0.0;
    }
    col += F.sunColor.rgb * disk * 25.0 * cloudBlock;
    oColor = vec4(col, 1.0);
}

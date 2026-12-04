#version 460
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"

layout(location = 0) in vec3 vPos;
layout(location = 1) in vec2 vFlow;
layout(location = 2) in vec2 vUV;
layout(location = 3) in vec4 vData;
layout(location = 0) out vec4 oColor;

float wh(vec2 p) {
    return texture(uNoise, p * 0.21).r * 0.55 + texture(uNoise, p * 0.53 + 0.3).g * 0.3 + texture(uNoise, p * 1.37 + 0.7).a * 0.15;
}
vec2 wgrad(vec2 p) {
    const float e = 0.07;
    return vec2(wh(p + vec2(e, 0.0)) - wh(p - vec2(e, 0.0)), wh(p + vec2(0.0, e)) - wh(p - vec2(0.0, e))) / (2.0 * e);
}
float linDepth(float z) { return z > 0.0 ? F.params.x / z : 1e6; }

void main() {
    float t = F.camPos.w;
    vec2 flow = vFlow;
    float speed = length(flow);
    float ph0 = fract(t * 0.25), ph1 = fract(t * 0.25 + 0.5);
    float w0 = 1.0 - abs(2.0 * ph0 - 1.0);
    vec2 p = vPos.xz;
    vec2 g = wgrad(p - flow * ph0 * 4.0) * w0 + wgrad(p - flow * ph1 * 4.0 + 0.37) * (1.0 - w0);
    g += wgrad(p * 0.37 + vec2(t * 0.03, -t * 0.02)) * 0.5;
    float strength = 0.07 + 0.14 * clamp(speed * 0.45, 0.0, 1.0);
    vec3 N = normalize(vec3(-g.x * strength, 1.0, -g.y * strength));

    vec3 V = normalize(F.camPos.xyz - vPos);
    ivec2 pix = ivec2(gl_FragCoord.xy);
    vec2 suv = gl_FragCoord.xy * F.screen.zw;
    float waterVD = linDepth(gl_FragCoord.z);
    float cosF = max(dot(-V, F.camFwd.xyz), 0.05);

    // refraction
    float thick0 = max(linDepth(texelFetch(uSceneDepth, pix, 0).r) - waterVD, 0.0) / cosF;
    vec2 ruv = suv + N.xz * 0.035 * clamp(thick0 * 0.5, 0.0, 1.0);
    float rvd = linDepth(textureLod(uSceneDepth, ruv, 0.0).r);
    if (rvd < waterVD) { ruv = suv; rvd = linDepth(texelFetch(uSceneDepth, pix, 0).r); }
    float thick = max(rvd - waterVD, 0.0) / cosF;
    vec3 refr = textureLod(uSceneColor, ruv, 0.0).rgb;
    vec3 absorb = exp(-thick * vec3(0.5, 0.2, 0.15));
    vec3 scatterCol = vec3(0.010, 0.026, 0.024) * (ambientLight(vec3(0, 1, 0)) + F.sunColor.rgb * 0.2);
    vec3 under = refr * absorb + scatterCol * (1.0 - absorb);

    // reflection: sky + screen space
    vec3 R = reflect(-V, N);
    R.y = abs(R.y);
    vec3 refl = skyColor(R);
    vec3 rp = vPos;
    float stepL = 0.5;
    for (int i = 0; i < 32; ++i) {
        rp += R * stepL;
        stepL *= 1.17;
        vec4 c = F.viewProj * vec4(rp, 1.0);
        if (c.w <= 0.0) break;
        vec2 uv = c.xy / c.w * 0.5 + 0.5;
        if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) break;
        float svd = linDepth(textureLod(uSceneDepth, uv, 0.0).r);
        float rayVD = c.w;
        if (rayVD > svd + 0.05 && rayVD - svd < stepL * 2.5 + 0.5) {
            vec3 hc = textureLod(uSceneColor, uv, 0.0).rgb;
            float edge = smoothstep(0.0, 0.1, min(min(uv.x, 1.0 - uv.x), min(uv.y, 1.0 - uv.y)));
            refl = mix(refl, hc, edge);
            break;
        }
    }

    float fres = 0.02 + 0.98 * pow(1.0 - max(dot(N, V), 0.0), 5.0);
    float sh = getShadow(vPos, vec3(0.0, 1.0, 0.0), waterVD);
    vec3 L = F.sunDir.xyz;
    vec3 H = normalize(L + V);
    float ndh = max(dot(N, H), 0.0);
    float specv = pow(ndh, 900.0) * 40.0 + pow(ndh, 90.0) * 0.6;
    vec3 col = mix(under, refl, fres) + F.sunColor.rgb * specv * sh * (0.02 + 0.98 * pow(1.0 - max(dot(H, V), 0.0), 5.0)) * 4.0;

    // foam in rapids and along the shore
    float foamN = texture(uNoise, (p - flow * t * 0.9) * 0.7).b * texture(uNoise, (p - flow * t * 1.1) * 0.27 + 0.3).r;
    float vthick = thick * max(V.y, 0.2);
    float shore = 1.0 - smoothstep(0.0, 0.3, vthick);
    float rapids = smoothstep(1.3, 3.0, speed);
    float foam = smoothstep(0.32, 0.6, foamN + shore * 0.3 + rapids * 0.35) * max(shore * 0.7, rapids);
    vec3 foamCol = (ambientLight(vec3(0, 1, 0)) + F.sunColor.rgb * max(L.y, 0.0) * sh) * 0.75;
    col = mix(col, foamCol, foam * 0.85);

    float edgeA = smoothstep(0.0, 0.1, vthick);
    col = mix(texelFetch(uSceneColor, pix, 0).rgb, col, edgeA);
    oColor = vec4(col, 1.0);
}

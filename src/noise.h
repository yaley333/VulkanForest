#pragma once
#include "common.h"

// Classic 2D gradient (Perlin) noise with optional periodicity, plus helpers.
struct Perlin {
    uint8_t p[512];

    void seed(uint32_t s) {
        for (int i = 0; i < 256; ++i) p[i] = uint8_t(i);
        Rng r(s);
        for (int i = 255; i > 0; --i) {
            int j = r.u32() % (i + 1);
            std::swap(p[i], p[j]);
        }
        for (int i = 0; i < 256; ++i) p[256 + i] = p[i];
    }

    static float fade(float t) { return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); }
    static float grad(int h, float x, float y) {
        switch (h & 7) {
            case 0: return x + y;
            case 1: return -x + y;
            case 2: return x - y;
            case 3: return -x - y;
            case 4: return x * 1.4142f;
            case 5: return -x * 1.4142f;
            case 6: return y * 1.4142f;
            default: return -y * 1.4142f;
        }
    }

    // period <= 0 : non periodic
    float noise(float x, float y, int period = 0) const {
        float fx = std::floor(x), fy = std::floor(y);
        int X = int(fx), Y = int(fy);
        float xf = x - fx, yf = y - fy;
        int X1 = X + 1, Y1 = Y + 1;
        if (period > 0) {
            X = ((X % period) + period) % period;
            Y = ((Y % period) + period) % period;
            X1 = ((X1 % period) + period) % period;
            Y1 = ((Y1 % period) + period) % period;
        }
        X &= 255; Y &= 255; X1 &= 255; Y1 &= 255;
        float u = fade(xf), v = fade(yf);
        int aa = p[p[X] + Y], ab = p[p[X] + Y1], ba = p[p[X1] + Y], bb = p[p[X1] + Y1];
        float x1 = glm::mix(grad(aa, xf, yf), grad(ba, xf - 1, yf), u);
        float x2 = glm::mix(grad(ab, xf, yf - 1), grad(bb, xf - 1, yf - 1), u);
        return glm::mix(x1, x2, v) * 0.75f;
    }

    float fbm(float x, float y, int oct, float lac = 2.0f, float gain = 0.5f) const {
        float a = 1.0f, s = 0.0f, n = 0.0f;
        for (int i = 0; i < oct; ++i) {
            s += a * noise(x, y);
            n += a;
            x = x * lac + 17.13f;
            y = y * lac - 9.71f;
            a *= gain;
        }
        return s / n;
    }

    float fbmPeriodic(float x, float y, int period, int oct) const {
        float a = 1.0f, s = 0.0f, n = 0.0f;
        for (int i = 0; i < oct; ++i) {
            s += a * noise(x, y, period);
            n += a;
            x *= 2.0f; y *= 2.0f; period *= 2;
            a *= 0.5f;
        }
        return s / n;
    }

    // ridged multifractal in [0,1]
    float ridged(float x, float y, int oct) const {
        float a = 0.5f, s = 0.0f, w = 1.0f, n = 0.0f;
        for (int i = 0; i < oct; ++i) {
            float r = 1.0f - std::abs(noise(x, y) * 1.3f);
            r = glm::clamp(r, 0.0f, 1.0f);
            r *= r;
            r *= w;
            w = glm::clamp(r * 2.0f, 0.0f, 1.0f);
            s += r * a;
            n += a;
            x = x * 2.03f + 3.1f;
            y = y * 2.03f - 1.7f;
            a *= 0.5f;
        }
        return s / n;
    }
};

// 3D value noise (for rocks)
inline float valueNoise3(vec3 p, uint32_t seed) {
    vec3 i = glm::floor(p);
    vec3 f = p - i;
    vec3 u = f * f * (3.0f - 2.0f * f);
    auto h = [&](int x, int y, int z) {
        uint32_t k = hash32(uint32_t(x) * 73856093u ^ uint32_t(y) * 19349663u ^ uint32_t(z) * 83492791u ^ seed);
        return (k >> 8) * (1.0f / 16777216.0f) * 2.0f - 1.0f;
    };
    int X = int(i.x), Y = int(i.y), Z = int(i.z);
    float a = glm::mix(h(X, Y, Z), h(X + 1, Y, Z), u.x);
    float b = glm::mix(h(X, Y + 1, Z), h(X + 1, Y + 1, Z), u.x);
    float c = glm::mix(h(X, Y, Z + 1), h(X + 1, Y, Z + 1), u.x);
    float d = glm::mix(h(X, Y + 1, Z + 1), h(X + 1, Y + 1, Z + 1), u.x);
    return glm::mix(glm::mix(a, b, u.y), glm::mix(c, d, u.y), u.z);
}

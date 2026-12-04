#pragma once
#define GLM_FORCE_DEPTH_ZERO_TO_ONE
#define GLM_FORCE_RADIANS
#define GLM_ENABLE_EXPERIMENTAL
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <cstdint>
#include <cmath>
#include <vector>
#include <thread>
#include <atomic>
#include <algorithm>

using glm::vec2;
using glm::vec3;
using glm::vec4;
using glm::mat3;
using glm::mat4;

struct Rng {
    uint64_t s;
    explicit Rng(uint64_t seed) : s(seed * 0x9E3779B97F4A7C15ull + 0x632BE59BD9B4E019ull) { if (!s) s = 1; u32(); }
    uint32_t u32() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return uint32_t(s >> 32); }
    float f() { return (u32() >> 8) * (1.0f / 16777216.0f); }
    float r(float a, float b) { return a + (b - a) * f(); }
    vec3 inSphere() {
        for (;;) {
            vec3 p(r(-1, 1), r(-1, 1), r(-1, 1));
            if (glm::dot(p, p) <= 1.0f) return p;
        }
    }
    vec3 dir() {
        for (;;) {
            vec3 p(r(-1, 1), r(-1, 1), r(-1, 1));
            float l = glm::dot(p, p);
            if (l > 0.01f && l <= 1.0f) return p / std::sqrt(l);
        }
    }
};

inline float smoothstepf(float e0, float e1, float x) {
    float t = glm::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline uint32_t hash32(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x;
}
inline float hash2f(int x, int y, uint32_t seed) {
    uint32_t h = hash32(uint32_t(x) * 73856093u ^ hash32(uint32_t(y) * 19349663u ^ seed));
    return (h >> 8) * (1.0f / 16777216.0f);
}

inline mat3 rotY(float a) {
    float c = std::cos(a), s = std::sin(a);
    // rotates +x toward -z for positive angles (right handed, y up)
    return mat3(vec3(c, 0, -s), vec3(0, 1, 0), vec3(s, 0, c));
}

template <class F>
void parallelFor(int n, F&& f) {
    int T = std::max(1u, std::thread::hardware_concurrency());
    std::atomic<int> next{0};
    std::vector<std::thread> th;
    for (int t = 0; t < T; ++t)
        th.emplace_back([&]() {
            int i;
            while ((i = next.fetch_add(1)) < n) f(i);
        });
    for (auto& t : th) t.join();
}

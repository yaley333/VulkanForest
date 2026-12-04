#include "world.h"
#include <chrono>
#include <cstdio>

static float segDist(vec2 p, vec2 a, vec2 b, float* tOut = nullptr) {
    vec2 ab = b - a;
    float l2 = glm::dot(ab, ab);
    float t = l2 > 0 ? glm::clamp(glm::dot(p - a, ab) / l2, 0.0f, 1.0f) : 0.0f;
    if (tOut) *tOut = t;
    return glm::length(p - (a + ab * t));
}
static float polyDist(vec2 p, const std::vector<vec2>& L) {
    float d = 1e9f;
    for (size_t i = 0; i + 1 < L.size(); ++i) d = std::min(d, segDist(p, L[i], L[i + 1]));
    return d;
}
static std::vector<vec2> resample(const std::vector<vec2>& in, float step) {
    std::vector<vec2> out;
    out.push_back(in[0]);
    float acc = 0;
    for (size_t i = 1; i < in.size(); ++i) {
        vec2 a = in[i - 1], b = in[i];
        float seg = glm::length(b - a);
        while (acc + seg >= step && seg > 1e-6f) {
            float t = (step - acc) / seg;
            a = glm::mix(a, b, t);
            out.push_back(a);
            seg = glm::length(b - a);
            acc = 0;
        }
        acc += seg;
    }
    if (glm::length(out.back() - in.back()) > step * 0.3f) out.push_back(in.back());
    return out;
}
static vec2 catmull(vec2 p0, vec2 p1, vec2 p2, vec2 p3, float t) {
    float t2 = t * t, t3 = t2 * t;
    return 0.5f * ((2.0f * p1) + (-p0 + p2) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 + (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t3);
}

float World::sample(const std::vector<float>& a, float x, float z) const {
    float fx = (x + size * 0.5f) / cell - 0.5f, fz = (z + size * 0.5f) / cell - 0.5f;
    fx = glm::clamp(fx, 0.0f, HRES - 1.001f);
    fz = glm::clamp(fz, 0.0f, HRES - 1.001f);
    int ix = int(fx), iz = int(fz);
    float tx = fx - ix, tz = fz - iz;
    const float* r0 = &a[size_t(iz) * HRES];
    const float* r1 = r0 + HRES;
    return glm::mix(glm::mix(r0[ix], r0[ix + 1], tx), glm::mix(r1[ix], r1[ix + 1], tx), tz);
}

vec3 World::normal(float x, float z) const {
    float e = cell;
    float l = height(x - e, z), r = height(x + e, z), d = height(x, z - e), u = height(x, z + e);
    return glm::normalize(vec3(l - r, 2.0f * e, d - u));
}

float World::baseHeight(float x, float z) const {
    float n1 = pn.fbm(x / 2200.f, z / 2200.f, 5);
    float n2 = pn.fbm(x / 520.f + 31.7f, z / 520.f - 11.3f, 5);
    float hgt = 70.f + 95.f * n1 + 30.f * n2;
    float r = std::max(std::abs(x), std::abs(z) * 1.05f);
    float edge = smoothstepf(2300.f, 3900.f, r + 250.f * pn.fbm(x / 900.f + 5.f, z / 900.f + 9.f, 3));
    if (edge > 0.0f) {
        float ridge = pn.ridged(x / 1300.f + 3.3f, z / 1300.f - 7.1f, 7);
        hgt += edge * (160.f + 600.f * ridge);
    }
    float dp = polyDist(vec2(x, z), plateauLine);
    if (dp < 1150.f) {
        dp += 170.f * pn.fbm(x / 700.f + 1.f, z / 700.f + 2.f, 4);
        float plat = smoothstepf(820.f, 430.f, dp);
        hgt += plat * (125.f + 18.f * n2);
    }
    float dv = polyDist(vec2(x, z), meadowLine);
    float valley = smoothstepf(650.f, 60.f, dv);
    hgt -= valley * 32.f * (1.0f - edge);
    return hgt;
}

int World::nearestRiverSample(vec2 p) const {
    int best = 0;
    float bd = 1e18f;
    for (size_t i = 0; i < river.size(); ++i) {
        vec2 d = river[i].p - p;
        float dd = glm::dot(d, d);
        if (dd < bd) { bd = dd; best = int(i); }
    }
    return best;
}

float World::riverSide(vec2 p) const {
    const RiverSample& r = river[nearestRiverSample(p)];
    vec2 d = p - r.p;
    return (r.dir.x * d.y - r.dir.y * d.x) >= 0 ? 1.0f : -1.0f;
}

void World::flatten(vec2 c, float radius, float blend, float target) {
    float R = radius + blend;
    int x0 = std::max(0, int((c.x - R + size * 0.5f) / cell)), x1 = std::min(HRES - 1, int((c.x + R + size * 0.5f) / cell));
    int z0 = std::max(0, int((c.y - R + size * 0.5f) / cell)), z1 = std::min(HRES - 1, int((c.y + R + size * 0.5f) / cell));
    for (int z = z0; z <= z1; ++z)
        for (int x = x0; x <= x1; ++x) {
            float d = glm::length(vec2(texelX(x), texelX(z)) - c);
            float w = smoothstepf(R, radius, d);
            float& hv = h[size_t(z) * HRES + x];
            hv = glm::mix(hv, target, w);
        }
}

void World::paintBare(vec2 c, float radius) {
    bareDiscsC.push_back(c);
    bareDiscsR.push_back(radius);
}

bool World::excluded(vec2 p, float extra) const {
    for (const vec3& e : exclusions)
        if (glm::length(vec2(e.x, e.y) - p) < e.z + extra) return true;
    return false;
}

// ---------------------------------------------------------------------------------------------
void World::buildRiver(const std::vector<vec2>& ctrl) {
    std::vector<vec2> dense;
    int n = int(ctrl.size());
    for (int i = 0; i + 1 < n; ++i) {
        vec2 p0 = ctrl[std::max(i - 1, 0)], p1 = ctrl[i], p2 = ctrl[i + 1], p3 = ctrl[std::min(i + 2, n - 1)];
        for (int k = 0; k < 64; ++k) dense.push_back(catmull(p0, p1, p2, p3, k / 64.0f));
    }
    dense.push_back(ctrl.back());
    std::vector<vec2> pts = resample(dense, 4.0f);
    size_t ns = pts.size();
    float total = (ns - 1) * 4.0f;
    std::vector<vec2> mp(ns);
    for (size_t i = 0; i < ns; ++i) {
        vec2 dir = glm::normalize(pts[std::min(i + 1, ns - 1)] - pts[i > 0 ? i - 1 : 0]);
        vec2 perp(-dir.y, dir.x);
        float s = i * 4.0f;
        float fade = smoothstepf(0.f, 250.f, s) * smoothstepf(0.f, 400.f, total - s);
        mp[i] = pts[i] + perp * (34.f * pn.fbm(s / 380.f, 3.3f, 3) + 9.f * pn.noise(s / 85.f, 9.1f)) * fade;
    }
    pts = resample(mp, 4.0f);
    ns = pts.size();
    river.resize(ns);
    std::vector<float> bank(ns), bankS(ns);
    for (size_t i = 0; i < ns; ++i) {
        river[i].p = pts[i];
        river[i].dir = glm::normalize(pts[std::min(i + 1, ns - 1)] - pts[i > 0 ? i - 1 : 0]);
        bank[i] = height(pts[i].x, pts[i].y);
    }
    for (size_t i = 0; i < ns; ++i) {
        float s = 0, c = 0;
        for (int k = -12; k <= 12; ++k) {
            int j = glm::clamp(int(i) + k, 0, int(ns) - 1);
            s += bank[j]; c += 1;
        }
        bankS[i] = s / c;
    }
    // running minimum: water always flows downhill
    std::vector<float> level(ns);
    level[0] = bankS[0] - 2.0f;
    for (size_t i = 1; i < ns; ++i) level[i] = std::min(level[i - 1] - 0.004f, bankS[i] - 2.0f);
    // limit slope (carve upstream deeper instead of producing cliffs of water)
    for (int i = int(ns) - 2; i >= 0; --i) level[i] = std::min(level[i], level[i + 1] + 0.12f);
    for (int pass = 0; pass < 6; ++pass) {
        std::vector<float> l2 = level;
        for (size_t i = 1; i + 1 < ns; ++i) l2[i] = 0.25f * level[i - 1] + 0.5f * level[i] + 0.25f * level[i + 1];
        level.swap(l2);
    }
    std::vector<float> canyon(ns);
    for (size_t i = 0; i < ns; ++i) canyon[i] = smoothstepf(14.f, 40.f, bankS[i] - level[i]);
    std::vector<float> cs(ns);
    for (size_t i = 0; i < ns; ++i) {
        float s = 0, c = 0;
        for (int k = -20; k <= 20; ++k) {
            int j = glm::clamp(int(i) + k, 0, int(ns) - 1);
            s += canyon[j]; c += 1;
        }
        cs[i] = s / c;
    }
    for (size_t i = 0; i < ns; ++i) {
        float f = float(i) / float(ns - 1);
        RiverSample& r = river[i];
        r.level = level[i];
        r.canyon = cs[i];
        r.halfW = glm::mix(2.3f, 4.8f, f) * glm::mix(1.0f, 0.85f, r.canyon) * (0.85f + 0.3f * (pn.noise(i * 0.015f, 4.4f) * 0.5f + 0.5f));
        int a = std::max(0, int(i) - 3), b = std::min(int(ns) - 1, int(i) + 3);
        float slope = (level[a] - level[b]) / std::max(1.0f, (b - a) * 4.0f);
        r.speed = 0.6f + glm::clamp(slope * 60.0f, 0.0f, 2.6f) + 0.3f * r.canyon;
    }
}

void World::carveRiver() {
    const int N = HRES;
    std::vector<float> bestD(size_t(N) * N, 1e9f);
    std::vector<float> bestS(size_t(N) * N, -1.0f);
    size_t ns = river.size();
    for (size_t i = 0; i + 1 < ns; ++i) {
        vec2 a = river[i].p, b = river[i + 1].p;
        float cmax = std::max(river[i].canyon, river[i + 1].canyon);
        float Rc = glm::mix(150.f, 330.f, cmax);
        int x0 = std::max(0, int((std::min(a.x, b.x) - Rc + size * 0.5f) / cell));
        int x1 = std::min(N - 1, int((std::max(a.x, b.x) + Rc + size * 0.5f) / cell));
        int z0 = std::max(0, int((std::min(a.y, b.y) - Rc + size * 0.5f) / cell));
        int z1 = std::min(N - 1, int((std::max(a.y, b.y) + Rc + size * 0.5f) / cell));
        vec2 ab = b - a;
        float l2 = glm::dot(ab, ab);
        for (int z = z0; z <= z1; ++z) {
            float pz = texelX(z);
            for (int x = x0; x <= x1; ++x) {
                vec2 p(texelX(x), pz);
                float t = glm::clamp(glm::dot(p - a, ab) / l2, 0.0f, 1.0f);
                vec2 q = a + ab * t - p;
                float d2 = glm::dot(q, q);
                size_t idx = size_t(z) * N + x;
                if (d2 < bestD[idx]) { bestD[idx] = d2; bestS[idx] = float(i) + t; }
            }
        }
    }
    parallelFor(N, [&](int z) {
        for (int x = 0; x < N; ++x) {
            size_t idx = size_t(z) * N + x;
            float s = bestS[idx];
            if (s < 0) continue;
            float d = std::sqrt(bestD[idx]);
            int i = std::min(int(s), int(river.size()) - 2);
            float f = s - i;
            const RiverSample &A = river[i], &B = river[i + 1];
            float level = glm::mix(A.level, B.level, f);
            float hw = glm::mix(A.halfW, B.halfW, f);
            float canyon = glm::mix(A.canyon, B.canyon, f);
            float Rc = glm::mix(150.f, 330.f, canyon);
            hw *= 1.0f + 0.35f * pn.noise(texelX(x) / 9.0f, texelX(z) / 9.0f);
            wdist[idx] = d - hw;
            if (d > Rc) continue;
            float px = texelX(x), pz = texelX(z);
            float prof;
            float dd = d - hw;
            if (d < hw) {
                prof = level - 0.15f - (1.0f + 0.6f * canyon) * (1.0f - (d / hw) * (d / hw));
            } else {
                float wallNoise = pn.fbm(px / 130.f, pz / 130.f, 3) * 22.f + pn.noise(px / 23.f, pz / 23.f) * 2.5f;
                float shore = 0.1f + 0.22f * std::min(dd, 3.0f);
                float x2 = std::max(dd - 3.0f - 8.0f * canyon + canyon * wallNoise, 0.0f);
                float gentle = 0.10f * x2 + 0.0012f * x2 * x2;
                // irregular cliff bands: tall steep risers, narrow ledges, phase warped by noise
                const float P = 24.f, Hs = 22.f;
                float ph = pn.fbm(px / 380.f + 3.f, pz / 380.f - 7.f, 2) * 0.55f;
                float tt = x2 / P + ph;
                float fr = tt - std::floor(tt);
                float riser = smoothstepf(0.12f, 0.88f, fr);
                float terr = Hs * (std::floor(tt) + riser - ph) + 0.18f * x2;
                terr = std::max(terr, 0.0f);
                prof = level + shore + glm::mix(gentle, terr, canyon);
            }
            float h0 = h[idx];
            float nh = std::min(h0, prof);
            if (dd >= 0 && dd < 10) nh = std::max(nh, level + 0.12f + 0.08f * dd);
            float w = smoothstepf(Rc, Rc * 0.85f, d);
            h[idx] = glm::mix(h0, nh, w);
            carve[idx] = canyon * smoothstepf(2.0f, 7.0f, h0 - h[idx]) * smoothstepf(0.0f, 6.0f, dd - 4.0f);
        }
    });
}

void World::carveLake() {
    // lake level = river level where it enters the lake
    lakeLevel = river.back().level;
    for (size_t i = 0; i < river.size(); ++i)
        if (glm::length(river[i].p - lakeC) < lakeR + 10.0f) { lakeLevel = river[i].level; break; }
    float Rl = lakeR * 1.5f + 120.f;
    const int N = HRES;
    parallelFor(N, [&](int z) {
        float pz = texelX(z);
        if (std::abs(pz - lakeC.y) > Rl) return;
        for (int x = 0; x < N; ++x) {
            float px = texelX(x);
            float d = glm::length(vec2(px, pz) - lakeC);
            if (d > Rl) continue;
            size_t idx = size_t(z) * N + x;
            float rr = lakeR + 45.f * pn.fbm(px / 170.f + 7.f, pz / 170.f + 3.f, 3);
            float prof = d < rr ? lakeLevel - 0.3f - 7.0f * (1.0f - (d / rr) * (d / rr))
                                : lakeLevel + 0.25f + (d - rr) * 0.07f + 0.0008f * (d - rr) * (d - rr);
            float h0 = h[idx];
            float nh = std::min(h0, prof);
            if (d >= rr && d - rr < 8.0f && wdist[idx] > 1.0f) nh = std::max(nh, lakeLevel + 0.15f + 0.06f * (d - rr));
            float w = smoothstepf(Rl, Rl * 0.85f, d);
            h[idx] = glm::mix(h0, nh, w);
            wdist[idx] = std::min(wdist[idx], d - rr);
        }
    });
}

// ---------------------------------------------------------------------------------------------
std::vector<vec2> World::makePath(vec2 a, vec2 b, float side, uint32_t seed) {
    std::vector<vec2> out;
    float L = glm::length(b - a);
    int n = std::max(2, int(L / 8.0f));
    vec2 dir = (b - a) / L;
    vec2 perp(-dir.y, dir.x);
    for (int i = 0; i <= n; ++i) {
        float t = float(i) / n;
        float fade = smoothstepf(0.0f, 0.12f, t) * smoothstepf(1.0f, 0.88f, t);
        vec2 p = glm::mix(a, b, t) + perp * (pn.fbm(t * L / 260.f + seed, 1.7f + seed, 3) * 60.f) * fade;
        // keep to the requested side of the river and away from water
        for (int it = 0; it < 3; ++it) {
            int ri = nearestRiverSample(p);
            const RiverSample& r = river[ri];
            vec2 rp(-r.dir.y, r.dir.x);
            float s = glm::dot(p - r.p, rp);
            float need = r.halfW + 10.0f + 25.0f * r.canyon;
            if (s * side < need && glm::length(p - r.p) < need + 60.0f) p = r.p + rp * side * need;
            float dl = glm::length(p - lakeC);
            if (dl < lakeR + 60.0f) p = lakeC + (p - lakeC) / dl * (lakeR + 60.0f);
        }
        out.push_back(p);
    }
    // relax
    for (int pass = 0; pass < 3; ++pass)
        for (size_t i = 1; i + 1 < out.size(); ++i) out[i] = glm::mix(out[i], (out[i - 1] + out[i + 1]) * 0.5f, 0.5f);
    return out;
}

void World::placeStructures() {
    Rng rng(777);
    auto H = [&](vec2 p) { return height(p.x, p.y); };

    // ---- spawn viewpoint on the east meadow
    {
        // hillside east of the creek with a view over the valley towards the canyon mouth
        vec2 p(700, 300);
        float best = -1e9f;
        for (float z = -300; z <= 900; z += 12)
            for (float x = 350; x <= 1500; x += 12) {
                if (waterDist(x, z) < 90.0f) continue;
                float hh = H(vec2(x, z));
                float score = hh - 0.045f * glm::length(vec2(x, z) - vec2(600, 250));
                if (score > best) { best = score; p = vec2(x, z); }
            }
        spawnPos = vec3(p.x, H(p) + 1.75f, p.y);
        vec2 tgt = river[nearestRiverSample(vec2(-150, -560))].p;
        vec2 d = glm::normalize(tgt - p);
        spawnYaw = std::atan2(d.x, -d.y);
        spawnPitch = -0.03f;
    }

    // ---- log cabin on east bank
    int ic = nearestRiverSample(vec2(400, 40));
    const RiverSample& rc = river[ic];
    vec2 perpC(-rc.dir.y, rc.dir.x);
    float sideC = perpC.x > 0 ? 1.0f : -1.0f;
    vec2 cabin = rc.p + perpC * sideC * (rc.halfW + 32.0f);
    float cabinY = H(cabin);
    flatten(cabin, 9.0f, 10.0f, cabinY);
    vec2 toRiver = -perpC * sideC;
    float cabinYaw = std::atan2(toRiver.x, toRiver.y);
    buildCabin(structures, vec3(cabin.x, cabinY, cabin.y), cabinYaw, 8.0f, 6.0f, 2.9f, 11);
    exclusions.push_back(vec3(cabin, 15.0f));
    paintBare(cabin, 7.5f);
    {
        mat3 R = rotY(cabinYaw);
        vec3 wp = vec3(cabin.x, cabinY, cabin.y) + R * vec3(5.6f, 0, -1.0f);
        buildWoodpile(structures, wp, cabinYaw);
        // fenced yard behind the cabin
        std::vector<vec2> fence;
        const vec2 loc[] = {{-9, 6}, {-11, -2}, {-10, -13}, {4, -15}, {12, -9}, {11, 2}};
        for (vec2 l : loc) {
            vec3 w = R * vec3(l.x, 0, l.y);
            fence.push_back(cabin + vec2(w.x, w.z));
        }
        buildFence(structures, *this, fence, 2.3f);
    }
    vec2 cabinDoor = cabin + toRiver * 6.0f;
    std::printf("  cabin at %.0f,%.0f\n", cabin.x, cabin.y);

    // ---- foot bridge across the creek, upstream of the cabin
    int ib = std::max(5, ic - 16);
    const RiverSample& rb = river[ib];
    vec2 perpB(-rb.dir.y, rb.dir.x);
    float span = rb.halfW + 5.0f;
    vec2 pa = rb.p + perpB * span, pb = rb.p - perpB * span;
    float deckY = std::max(rb.level + 1.3f, std::max(H(pa), H(pb)) + 0.15f);
    buildFootBridge(structures, vec3(pa.x, deckY, pa.y), vec3(pb.x, deckY, pb.y), 2.4f);
    exclusions.push_back(vec3(pa, 6.0f));
    exclusions.push_back(vec3(pb, 6.0f));
    paintBare(pa, 3.0f);
    paintBare(pb, 3.0f);
    std::printf("  foot bridge at %.0f,%.0f\n", rb.p.x, rb.p.y);
    vec2 bridgeNear = riverSide(pa) == sideC ? pa : pb;
    vec2 bridgeFar = bridgeNear == pa ? pb : pa;
    float sideFar = -sideC;

    // ---- lake hut and pier
    vec2 lakeDir = glm::normalize(vec2(1600, 1700) - lakeC);
    float shoreD = lakeR;
    for (float d = 30.0f; d < lakeR * 2.0f; d += 1.0f) {
        vec2 p = lakeC + lakeDir * d;
        if (H(p) > lakeLevel + 0.2f) { shoreD = d; break; }
    }
    vec2 hut = lakeC + lakeDir * (shoreD + 20.0f);
    float hutY = H(hut);
    flatten(hut, 6.5f, 8.0f, hutY);
    buildCabin(structures, vec3(hut.x, hutY, hut.y), std::atan2(-lakeDir.x, -lakeDir.y), 5.5f, 4.5f, 2.5f, 23);
    exclusions.push_back(vec3(hut, 11.0f));
    paintBare(hut, 5.5f);
    vec2 pierStart = lakeC + lakeDir * (shoreD + 3.0f);
    buildPier(structures, vec3(pierStart.x, H(pierStart), pierStart.y), -lakeDir, 16.0f, lakeLevel + 0.7f);
    exclusions.push_back(vec3(pierStart, 6.0f));

    // ---- ruined watchtower on the highest nearby hill
    vec2 best(1400, -900);
    float bh = -1e9f;
    for (float z = -1400; z <= -400; z += 10)
        for (float x = 900; x <= 1900; x += 10) {
            vec2 p(x, z);
            if (waterDist(x, z) < 60.0f) continue;
            float hh = H(p);
            if (hh > bh) { bh = hh; best = p; }
        }
    float towerY = H(best);
    std::printf("  tower at %.0f,%.0f (h %.0f)\n", best.x, best.y, H(best));
    flatten(best, 8.0f, 7.0f, towerY);
    buildRuinTower(structures, *this, vec3(best.x, towerY, best.y), 4.2f, 15.0f, 5);
    exclusions.push_back(vec3(best, 18.0f));
    paintBare(best, 8.0f);

    // ---- suspension bridge across the canyon
    bool haveCB = false;
    vec2 cbA(0), cbB(0);
    {
        float bestSpan = 1e9f;
        for (size_t i = 40; i + 40 < river.size(); i += 2) {
            const RiverSample& r = river[i];
            if (r.canyon < 0.92f) continue;
            vec2 perp(-r.dir.y, r.dir.x);
            float ds[2];
            float minFar = 1e9f;
            bool ok = true;
            for (int s = 0; s < 2; ++s) {
                float sg = s == 0 ? 1.0f : -1.0f;
                float hFar = H(r.p + perp * sg * 340.0f);
                minFar = std::min(minFar, hFar);
                float thr = r.level + 0.9f * (hFar - r.level);
                ds[s] = -1;
                for (float d = r.halfW + 5.0f; d < 330.0f; d += 2.0f)
                    if (H(r.p + perp * sg * d) >= thr) { ds[s] = d; break; }
                if (ds[s] < 0) ok = false;
            }
            if (!ok || minFar - r.level < 50.0f) continue;
            float sp = ds[0] + ds[1];
            if (sp < 60.0f || sp > 240.0f) continue;
            if (sp < bestSpan) {
                bestSpan = sp;
                cbA = r.p + perp * (ds[0] + 4.0f);
                cbB = r.p - perp * (ds[1] + 4.0f);
                haveCB = true;
            }
        }
        if (haveCB) {
            buildSuspensionBridge(structures, vec3(cbA.x, H(cbA) + 0.35f, cbA.y), vec3(cbB.x, H(cbB) + 0.35f, cbB.y), 1.8f);
            exclusions.push_back(vec3(cbA, 12.0f));
            exclusions.push_back(vec3(cbB, 12.0f));
            paintBare(cbA, 4.0f);
            paintBare(cbB, 4.0f);
            std::printf("  canyon bridge span %.0f m, %.0f,%.0f -> %.0f,%.0f\n", bestSpan, cbA.x, cbA.y, cbB.x, cbB.y);
        }
    }

    // ---- power line across the valley
    {
        vec2 A(-2900, 760), B(3000, -330);
        vec2 dir = glm::normalize(B - A);
        float L = glm::length(B - A);
        float yaw = std::atan2(dir.x, dir.y);
        std::vector<std::vector<vec3>> attach;
        for (float t = 0; t <= L; t += 470.0f) {
            vec2 p = A + dir * t;
            for (int k = 0; k < 8 && (waterDist(p.x, p.y) < 30.0f || excluded(p, 10.0f)); ++k) p += dir * 35.0f;
            if (std::max(std::abs(p.x), std::abs(p.y)) > 3800.0f) continue;
            vec2 side(-dir.y, dir.x);
            float by = 1e9f;
            for (int c = 0; c < 4; ++c) {
                vec2 q = p + dir * ((c & 1) ? 3.6f : -3.6f) + side * ((c & 2) ? 3.6f : -3.6f);
                by = std::min(by, H(q));
            }
            attach.push_back(buildPylon(structures, vec3(p.x, by - 0.2f, p.y), yaw, 42.0f));
            exclusions.push_back(vec3(p, 9.0f));
            paintBare(p, 4.5f);
        }
        for (size_t i = 0; i + 1 < attach.size(); ++i)
            for (size_t k = 0; k < attach[i].size() && k < attach[i + 1].size(); ++k) {
                float span2 = glm::length(attach[i + 1][k] - attach[i][k]);
                buildCable(structures, attach[i][k], attach[i + 1][k], 5.0f + span2 * 0.012f, 0.045f);
            }
    }

    // ---- paths
    paths.push_back(makePath(cabinDoor, bridgeNear, sideC, 1));
    if (haveCB) {
        vec2 rim = riverSide(cbA) == sideFar ? cbA : cbB;
        paths.push_back(makePath(bridgeFar, rim, sideFar, 2));
    }
    paths.push_back(makePath(cabinDoor, best, sideC, 3));
    paths.push_back(makePath(cabinDoor, hut, sideC, 4));
    exclusions.push_back(vec3(spawnPos.x, spawnPos.z, 3.0f));
}

// ---------------------------------------------------------------------------------------------
float World::forestDensity(float x, float z) const {
    float n = pn.fbm(x / 850.f + 3.f, z / 850.f - 5.f, 4) * 0.9f + pn.fbm(x / 190.f, z / 190.f, 3) * 0.4f;
    float f = smoothstepf(-0.14f, 0.12f, n);
    float wd = waterDist(x, z);
    float rip = smoothstepf(3.f, 7.f, wd) * smoothstepf(40.f, 14.f, wd) * smoothstepf(-0.2f, 0.3f, pn.noise(x / 70.f, z / 70.f));
    f = std::max(f, rip * 0.85f);
    float hh = height(x, z);
    f *= smoothstepf(760.f, 560.f, hh);
    vec3 nn = normal(x, z);
    f *= smoothstepf(0.62f, 0.8f, nn.y);
    float ds = glm::length(vec2(x, z) - vec2(spawnPos.x, spawnPos.z));
    f *= glm::mix(0.12f, 1.0f, smoothstepf(70.f, 280.f, ds));
    if (wd < 2.5f) f = 0.0f;
    f *= 1.0f - 0.85f * sample(carve, x, z);
    return glm::clamp(f, 0.0f, 1.0f);
}

void World::computeSplat() {
    splat.assign(size_t(SRES) * SRES * 4, 0);
    float sc = size / SRES;
    parallelFor(SRES, [&](int z) {
        for (int x = 0; x < SRES; ++x) {
            float wx = -size * 0.5f + (x + 0.5f) * sc, wz = -size * 0.5f + (z + 0.5f) * sc;
            int fx = x * 2, fz = z * 2;
            float wd = std::min(std::min(wdist[size_t(fz) * HRES + fx], wdist[size_t(fz) * HRES + fx + 1]),
                                std::min(wdist[size_t(fz + 1) * HRES + fx], wdist[size_t(fz + 1) * HRES + fx + 1]));
            size_t o = (size_t(z) * SRES + x) * 4;
            splat[o + 0] = uint8_t(glm::clamp((wd + 4.0f) / 40.0f, 0.0f, 1.0f) * 255.0f + 0.5f);
            splat[o + 2] = uint8_t(forestDensity(wx, wz) * 255.0f + 0.5f);
            float fl = pn.noise(wx / 70.f + 11.f, wz / 70.f - 3.f) * 0.5f + 0.5f + 0.25f * pn.noise(wx / 17.f, wz / 17.f);
            float cr = std::max(std::max(carve[size_t(fz) * HRES + fx], carve[size_t(fz) * HRES + fx + 1]),
                                std::max(carve[size_t(fz + 1) * HRES + fx], carve[size_t(fz + 1) * HRES + fx + 1]));
            float a = cr > 0.02f ? 0.5f + 0.5f * cr : 0.5f * smoothstepf(0.5f, 0.72f, fl);
            splat[o + 3] = uint8_t(a * 255.0f + 0.5f);
        }
    });
    auto paintG = [&](vec2 p0, vec2 p1, float r0, float r1) {
        float R = std::max(r0, r1) + sc;
        int x0 = std::max(0, int((std::min(p0.x, p1.x) - R + size * 0.5f) / sc)), x1 = std::min(SRES - 1, int((std::max(p0.x, p1.x) + R + size * 0.5f) / sc));
        int z0 = std::max(0, int((std::min(p0.y, p1.y) - R + size * 0.5f) / sc)), z1 = std::min(SRES - 1, int((std::max(p0.y, p1.y) + R + size * 0.5f) / sc));
        for (int z = z0; z <= z1; ++z)
            for (int x = x0; x <= x1; ++x) {
                vec2 p(-size * 0.5f + (x + 0.5f) * sc, -size * 0.5f + (z + 0.5f) * sc);
                float d = segDist(p, p0, p1);
                float v = smoothstepf(r0, r1, d);
                uint8_t& g = splat[(size_t(z) * SRES + x) * 4 + 1];
                g = std::max(g, uint8_t(v * 255.0f + 0.5f));
            }
    };
    for (auto& path : paths)
        for (size_t i = 0; i + 1 < path.size(); ++i) paintG(path[i], path[i + 1], 3.0f, 1.0f);
    for (size_t i = 0; i < bareDiscsC.size(); ++i) paintG(bareDiscsC[i], bareDiscsC[i], bareDiscsR[i], bareDiscsR[i] * 0.55f);
}

void World::placeVegetation() {
    const float CELL = 6.5f;
    const float EXT = 3700.0f;
    int n = int(2 * EXT / CELL);
    std::vector<std::vector<Placement>> rows(n);
    auto bareAt = [&](float x, float z) {
        int sx = glm::clamp(int((x + size * 0.5f) / (size / SRES)), 0, SRES - 1);
        int sz = glm::clamp(int((z + size * 0.5f) / (size / SRES)), 0, SRES - 1);
        return splat[(size_t(sz) * SRES + sx) * 4 + 1] / 255.0f;
    };
    parallelFor(n, [&](int j) {
        for (int i = 0; i < n; ++i) {
            float r = hash2f(i, j, 1);
            if (r > 0.95f) continue;
            float x = -EXT + (i + hash2f(i, j, 2)) * CELL;
            float z = -EXT + (j + hash2f(i, j, 3)) * CELL;
            float F = forestDensity(x, z);
            if (r > F * 0.92f + 0.006f) continue;
            if (bareAt(x, z) > 0.2f) continue;
            if (excluded(vec2(x, z), 0.0f)) continue;
            float wd = waterDist(x, z);
            if (wd < 2.5f) continue;
            float hh = height(x, z);
            vec3 nn = normal(x, z);
            float pc = glm::clamp(0.18f + 0.7f * smoothstepf(140.f, 420.f, hh) + 0.25f * smoothstepf(0.9f, 0.75f, nn.y), 0.0f, 0.92f);
            float rv = hash2f(i, j, 4), rb = hash2f(i, j, 5);
            int var;
            bool edge = F < 0.4f;
            if (rb < (edge ? 0.3f : 0.06f) + (wd < 25.0f ? 0.25f : 0.0f)) var = TV_BUSH;
            else if (rv < pc) var = hash2f(i, j, 6) < 0.5f ? TV_SPRUCE_A : TV_SPRUCE_B;
            else {
                float q = hash2f(i, j, 7);
                var = q < 0.42f ? TV_BROAD_A : (q < 0.8f ? TV_BROAD_B : TV_BIRCH);
            }
            float sc;
            if (var == TV_BUSH) sc = glm::mix(0.7f, 1.3f, hash2f(i, j, 8));
            else if (var >= TV_SPRUCE_A) sc = glm::mix(0.7f, 1.2f, hash2f(i, j, 8));
            else sc = glm::mix(0.8f, 1.2f, hash2f(i, j, 8));
            Placement p;
            p.pos = vec3(x, hh - 0.15f - (1.0f - nn.y) * 1.5f, z);
            p.scale = sc;
            p.yaw = hash2f(i, j, 9) * 6.2831853f;
            p.tint = hash2f(i, j, 10);
            p.seed = hash2f(i, j, 11);
            p.variant = var;
            rows[j].push_back(p);
        }
    });
    for (auto& r : rows) trees.insert(trees.end(), r.begin(), r.end());

    // rocks
    Rng rr(4321);
    auto addRock = [&](vec2 p, float scale) {
        if (excluded(p, scale) || bareAt(p.x, p.y) > 0.3f) return;
        Placement q;
        q.pos = vec3(p.x, height(p.x, p.y) - scale * 0.22f, p.y);
        q.scale = scale;
        q.yaw = rr.r(0, 6.2831853f);
        q.tint = rr.f();
        q.seed = rr.f();
        q.variant = int(rr.u32() % ROCK_VARIANTS);
        rocks.push_back(q);
    };
    for (size_t i = 0; i < river.size(); ++i) {
        const RiverSample& r = river[i];
        if (rr.f() > 0.3f + 0.6f * r.canyon) continue;
        vec2 perp(-r.dir.y, r.dir.x);
        float side = rr.f() < 0.5f ? -1.0f : 1.0f;
        float off = r.halfW + rr.r(-1.0f, 5.0f + 14.0f * r.canyon);
        addRock(r.p + perp * side * off, rr.r(0.3f, 1.1f) * (1.0f + 1.8f * r.canyon * rr.f()));
    }
    // canyon walls / terraces
    for (int k = 0; k < 3500; ++k) {
        const RiverSample& r = river[rr.u32() % river.size()];
        if (r.canyon < 0.5f) continue;
        vec2 perp(-r.dir.y, r.dir.x);
        vec2 p = r.p + perp * rr.r(-260.0f, 260.0f);
        if (waterDist(p.x, p.y) < 0.5f) continue;
        if (normal(p.x, p.y).y > 0.92f && rr.f() < 0.6f) continue;
        addRock(p, rr.r(0.8f, 3.5f));
    }
    // scattered: meadows, forests, mountains
    for (int k = 0; k < 9000; ++k) {
        vec2 p(rr.r(-3700, 3700), rr.r(-3700, 3700));
        float wd = waterDist(p.x, p.y);
        if (wd < 1.0f) continue;
        float hh = height(p.x, p.y);
        float ny = normal(p.x, p.y).y;
        if (hh > 450.0f || ny < 0.75f) addRock(p, rr.r(1.5f, 6.0f));
        else if (forestDensity(p.x, p.y) > 0.3f) { if (rr.f() < 0.5f) addRock(p, rr.r(0.4f, 1.8f)); }
        else if (rr.f() < 0.25f) addRock(p, rr.r(0.3f, 1.4f));
    }
}

void World::buildWaterMesh() {
    // river ribbon
    size_t ns = river.size();
    const int AC = 6;
    uint32_t prevRow = 0;
    bool havePrev = false;
    float along = 0.0f;
    for (size_t i = 0; i < ns; ++i) {
        const RiverSample& r = river[i];
        if (glm::length(r.p - lakeC) < lakeR - 30.0f) break;
        if (i > 0) along += glm::length(r.p - river[i - 1].p);
        vec2 perp(-r.dir.y, r.dir.x);
        uint32_t row = water.base();
        for (int k = 0; k <= AC; ++k) {
            float a = float(k) / AC;
            float off = (a * 2.0f - 1.0f) * (r.halfW + 2.0f);
            vec2 p = r.p + perp * off;
            float edge = 1.0f - std::abs(a * 2.0f - 1.0f);
            float sp = r.speed * (0.45f + 0.55f * std::sqrt(edge));
            Vertex v;
            v.pos = vec3(p.x, r.level, p.y);
            v.nrm = vec3(r.dir.x * sp, 0.0f, r.dir.y * sp);
            v.uv = vec2(a, along);
            v.data = vec4(r.canyon, r.halfW, 0.0f, 0.0f);
            water.v.push_back(v);
        }
        if (havePrev)
            for (int k = 0; k < AC; ++k) water.quad(prevRow + k, prevRow + k + 1, row + k + 1, row + k);
        prevRow = row;
        havePrev = true;
    }
    // lake disc
    const int RINGS = 10, SEG = 72;
    uint32_t c0 = water.base();
    water.v.push_back({vec3(lakeC.x, lakeLevel, lakeC.y), vec3(0), vec2(0), vec4(0, 0, 1, 0)});
    for (int r = 1; r <= RINGS; ++r) {
        float rad = (lakeR * 1.45f) * float(r) / RINGS;
        for (int s = 0; s < SEG; ++s) {
            float a = float(s) / SEG * 6.2831853f;
            vec2 p = lakeC + vec2(std::cos(a), std::sin(a)) * rad;
            water.v.push_back({vec3(p.x, lakeLevel, p.y), vec3(0), vec2(0), vec4(0, 0, 1, 0)});
        }
    }
    for (int s = 0; s < SEG; ++s) water.tri(c0, c0 + 1 + s, c0 + 1 + (s + 1) % SEG);
    for (int r = 1; r < RINGS; ++r) {
        uint32_t a0 = c0 + 1 + (r - 1) * SEG, b0 = c0 + 1 + r * SEG;
        for (int s = 0; s < SEG; ++s) {
            int s1 = (s + 1) % SEG;
            water.quad(a0 + s, a0 + s1, b0 + s1, b0 + s);
        }
    }
}

// ---------------------------------------------------------------------------------------------
void World::generate(uint32_t seed) {
    using clk = std::chrono::steady_clock;
    auto t0 = clk::now();
    auto lap = [&](const char* what) {
        double ms = std::chrono::duration<double, std::milli>(clk::now() - t0).count();
        std::printf("  %-28s %8.0f ms\n", what, ms);
        std::fflush(stdout);
    };
    pn.seed(seed);
    std::vector<vec2> ctrl = {{-600, -3050}, {-450, -2700}, {-720, -2350}, {-560, -1900}, {-820, -1400}, {-560, -950},
                              {-150, -560},  {250, -200},   {430, 300},    {260, 820},    {620, 1330},   {1150, 1950}};
    plateauLine.assign(ctrl.begin() + 2, ctrl.begin() + 6);
    meadowLine.assign(ctrl.begin() + 5, ctrl.end());
    lakeC = ctrl.back();

    h.assign(size_t(HRES) * HRES, 0.0f);
    wdist.assign(size_t(HRES) * HRES, 1e4f);
    carve.assign(size_t(HRES) * HRES, 0.0f);
    parallelFor(HRES, [&](int z) {
        float wz = texelX(z);
        for (int x = 0; x < HRES; ++x) h[size_t(z) * HRES + x] = baseHeight(texelX(x), wz);
    });
    lap("base terrain");
    buildRiver(ctrl);
    carveRiver();
    lap("river & canyon");
    carveLake();
    valleyLevel = lakeLevel;
    lap("lake");
    placeStructures();
    lap("structures");
    computeSplat();
    lap("splat");
    placeVegetation();
    lap("vegetation");
    buildWaterMesh();
    carve.clear();
    carve.shrink_to_fit();
    hMin = 1e9f; hMax = -1e9f;
    for (float v : h) { hMin = std::min(hMin, v); hMax = std::max(hMax, v); }
    hMin -= 1.0f; hMax += 1.0f;
    spawnPos.y = height(spawnPos.x, spawnPos.z) + 1.75f;
    std::printf("  trees: %zu  rocks: %zu  structures: %zu verts  river samples: %zu\n", trees.size(), rocks.size(),
                structures.v.size(), river.size());
    std::printf("  height range %.1f .. %.1f, lake level %.1f, spawn %.0f,%.0f,%.0f\n", hMin, hMax, lakeLevel, spawnPos.x, spawnPos.y, spawnPos.z);
}

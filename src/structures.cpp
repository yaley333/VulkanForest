#include "world.h"

static const float PI = 3.14159265358979f;

// slab from p0 (high) to p1 (low) in local space of R (descending along +-z)
static void slab(MeshData& m, const mat3& R, vec3 base, vec3 p0, vec3 p1, float halfX, float thick, float mat) {
    vec3 d = glm::normalize(p1 - p0);
    vec3 xa = d.z >= 0 ? vec3(1, 0, 0) : vec3(-1, 0, 0);
    vec3 n = glm::normalize(glm::cross(d, xa));
    mat3 S(xa, n, d);
    float len = glm::length(p1 - p0);
    addBox(m, base + R * ((p0 + p1) * 0.5f), vec3(halfX, thick, len * 0.5f), R * S, mat);
}

static void window(MeshData& m, const mat3& R, vec3 c) {
    // c is the outer face center, R maps local z to wall normal
    addBox(m, c + R * vec3(0, 0, -0.01f), vec3(0.62f, 0.52f, 0.035f), R, MAT_DARKWOOD);
    addBox(m, c + R * vec3(0, 0, 0.02f), vec3(0.5f, 0.42f, 0.03f), R, MAT_GLASS);
    addBox(m, c + R * vec3(0, 0, 0.06f), vec3(0.035f, 0.42f, 0.02f), R, MAT_DARKWOOD);
    addBox(m, c + R * vec3(0, 0.05f, 0.06f), vec3(0.5f, 0.03f, 0.02f), R, MAT_DARKWOOD);
    // sill
    addBox(m, c + R * vec3(0, -0.5f, 0.08f), vec3(0.68f, 0.04f, 0.1f), R, MAT_PLANK);
}

void buildCabin(MeshData& m, vec3 base, float yaw, float W, float D, float wallH, uint32_t seed) {
    mat3 R = rotY(yaw);
    auto P = [&](vec3 l) { return base + R * l; };
    addBox(m, P(vec3(0, -0.2f, 0)), vec3(W * 0.5f + 0.35f, 0.6f, D * 0.5f + 0.35f), R, MAT_STONE);
    const float r = 0.16f;
    const float y0 = 0.4f + r;
    const float step = 2.0f * r * 0.9f;
    int layers = int(wallH / step);
    for (int k = 0; k < layers; ++k) {
        float y = y0 + k * step;
        for (int s = -1; s <= 1; s += 2) {
            addCylinder(m, P(vec3(-W * 0.5f - 0.4f, y, s * D * 0.5f)), P(vec3(W * 0.5f + 0.4f, y, s * D * 0.5f)), r, 8, MAT_LOG);
            addCylinder(m, P(vec3(s * W * 0.5f, y + step * 0.5f, -D * 0.5f - 0.4f)), P(vec3(s * W * 0.5f, y + step * 0.5f, D * 0.5f + 0.4f)), r, 8, MAT_LOG);
        }
    }
    float wallTop = y0 + layers * step;
    const float pitch = 0.66f;
    float ridgeH = wallTop + D * 0.5f * std::tan(pitch);
    // gable logs
    for (float y = wallTop + step * 0.5f; y < ridgeH - 0.15f; y += step) {
        float hl = (ridgeH - y) / std::tan(pitch);
        for (int s = -1; s <= 1; s += 2) addCylinder(m, P(vec3(s * W * 0.5f, y, -hl)), P(vec3(s * W * 0.5f, y, hl)), r, 8, MAT_LOG);
    }
    // roof
    float eave = D * 0.5f + 0.75f;
    float eaveY = ridgeH - eave * std::tan(pitch);
    for (int s = -1; s <= 1; s += 2)
        slab(m, R, base, vec3(0, ridgeH + 0.2f, 0), vec3(0, eaveY + 0.2f, s * eave), W * 0.5f + 0.65f, 0.09f, MAT_ROOF);
    addCylinder(m, P(vec3(-W * 0.5f - 0.65f, ridgeH + 0.3f, 0)), P(vec3(W * 0.5f + 0.65f, ridgeH + 0.3f, 0)), 0.12f, 6, MAT_ROOF);
    // door + windows on the front (+z)
    float fz = D * 0.5f + r;
    addBox(m, P(vec3(W * 0.2f, 0.4f + 1.05f, fz)), vec3(0.6f, 1.12f, 0.05f), R, MAT_LOG);
    addBox(m, P(vec3(W * 0.2f, 0.4f + 1.02f, fz + 0.06f)), vec3(0.48f, 1.02f, 0.04f), R, MAT_DARKWOOD);
    window(m, R, P(vec3(-W * 0.22f, 1.85f, fz + 0.02f)));
    {
        mat3 Rs = R * rotY(PI * 0.5f);
        window(m, Rs, P(vec3(W * 0.5f + r + 0.02f, 1.85f, 0.0f)));
        mat3 Rs2 = R * rotY(-PI * 0.5f);
        window(m, Rs2, P(vec3(-W * 0.5f - r - 0.02f, 1.85f, -D * 0.12f)));
    }
    // chimney
    {
        float cy0 = wallTop - 0.6f, cy1 = ridgeH + 1.1f;
        addBox(m, P(vec3(-W * 0.5f + 1.0f, (cy0 + cy1) * 0.5f, -D * 0.22f)), vec3(0.42f, (cy1 - cy0) * 0.5f, 0.42f), R, MAT_STONE);
        addBox(m, P(vec3(-W * 0.5f + 1.0f, cy1 + 0.05f, -D * 0.22f)), vec3(0.5f, 0.07f, 0.5f), R, MAT_STONE);
    }
    // porch
    addBox(m, P(vec3(0, 0.42f, fz + 1.25f)), vec3(W * 0.5f + 0.2f, 0.07f, 1.15f), R, MAT_PLANK);
    for (int s = -1; s <= 1; s += 2) {
        float x = s * (W * 0.5f - 0.1f);
        addCylinder(m, P(vec3(x, 0.45f, fz + 2.2f)), P(vec3(x, wallTop + 0.05f, fz + 2.2f)), 0.1f, 6, MAT_LOG);
    }
    slab(m, R, base, vec3(0, wallTop + 0.25f, fz - 0.1f), vec3(0, wallTop - 0.2f, fz + 2.6f), W * 0.5f + 0.4f, 0.07f, MAT_ROOF);
    // steps
    addBox(m, P(vec3(W * 0.2f, 0.18f, fz + 2.6f)), vec3(0.7f, 0.1f, 0.25f), R, MAT_PLANK);
    (void)seed;
}

void buildWoodpile(MeshData& m, vec3 base, float yaw) {
    mat3 R = rotY(yaw);
    for (int row = 0; row < 4; ++row)
        for (int k = 0; k < 7 - row; ++k) {
            float x = -0.85f + k * 0.26f + row * 0.13f;
            float y = 0.13f + row * 0.22f;
            addCylinder(m, base + R * vec3(-0.55f, y, x), base + R * vec3(0.55f, y, x), 0.12f, 7, MAT_LOG);
        }
}

void buildFence(MeshData& m, const World& w, const std::vector<vec2>& pts, float spacing) {
    std::vector<vec3> posts;
    for (size_t i = 0; i + 1 < pts.size(); ++i) {
        vec2 a = pts[i], b = pts[i + 1];
        float L = glm::length(b - a);
        int n = std::max(1, int(L / spacing));
        for (int k = 0; k < n; ++k) {
            vec2 p = glm::mix(a, b, float(k) / n);
            posts.push_back(vec3(p.x, w.height(p.x, p.y), p.y));
        }
    }
    posts.push_back(vec3(pts.back().x, w.height(pts.back().x, pts.back().y), pts.back().y));
    for (size_t i = 0; i < posts.size(); ++i) {
        vec3 p = posts[i];
        addBox(m, p + vec3(0, 0.5f, 0), vec3(0.06f, 0.7f, 0.06f), rotY(float(i) * 0.37f), MAT_LOG);
        if (i + 1 < posts.size()) {
            vec3 q = posts[i + 1];
            addBeam(m, p + vec3(0, 0.5f, 0), q + vec3(0, 0.5f, 0), 0.05f, 0.09f, MAT_LOG);
            addBeam(m, p + vec3(0, 0.98f, 0), q + vec3(0, 0.98f, 0), 0.05f, 0.09f, MAT_LOG);
        }
    }
}

void buildFootBridge(MeshData& m, vec3 a, vec3 b, float width) {
    vec3 d = b - a;
    vec3 dir = glm::normalize(vec3(d.x, 0, d.z));
    vec3 up(0, 1, 0);
    vec3 across = glm::normalize(glm::cross(up, dir));
    float L = glm::length(vec2(d.x, d.z));
    for (int s = -1; s <= 1; s += 2) {
        vec3 o = across * (s * (width * 0.5f - 0.25f)) + vec3(0, -0.3f, 0);
        addCylinder(m, a - dir * 1.4f + o, b + dir * 1.4f + o, 0.2f, 8, MAT_LOG);
    }
    mat3 PR(across, up, glm::cross(across, up));
    for (float t = -1.0f; t <= L + 1.0f; t += 0.27f) {
        vec3 c = a + dir * t + vec3(0, -0.05f, 0);
        addBox(m, c, vec3(width * 0.5f, 0.04f, 0.115f), PR, MAT_PLANK);
    }
    for (int s = -1; s <= 1; s += 2) {
        vec3 o = across * (s * (width * 0.5f - 0.06f));
        int np = std::max(2, int((L + 2.0f) / 1.6f));
        for (int k = 0; k <= np; ++k) {
            vec3 p = a - dir * 1.0f + dir * ((L + 2.0f) * k / np) + o;
            addBox(m, p + vec3(0, 0.5f, 0), vec3(0.07f, 0.55f, 0.07f), mat3(dir, up, glm::cross(dir, up)), MAT_LOG);
        }
        addCylinder(m, a - dir * 1.0f + o + vec3(0, 1.02f, 0), b + dir * 1.0f + o + vec3(0, 1.02f, 0), 0.055f, 6, MAT_LOG);
        addCylinder(m, a - dir * 1.0f + o + vec3(0, 0.55f, 0), b + dir * 1.0f + o + vec3(0, 0.55f, 0), 0.04f, 6, MAT_LOG);
    }
}

void buildSuspensionBridge(MeshData& m, vec3 a, vec3 b, float width) {
    vec3 d = b - a;
    float L = glm::length(vec2(d.x, d.z));
    vec3 dirH = glm::normalize(vec3(d.x, 0, d.z));
    vec3 up(0, 1, 0);
    vec3 across = glm::normalize(glm::cross(up, dirH));
    float sag = 0.022f * L;
    auto deck = [&](float t) { return glm::mix(a, b, t) - vec3(0, sag * 4.0f * t * (1.0f - t), 0); };
    // planks
    int np = int(L / 0.32f);
    for (int k = 0; k <= np; ++k) {
        float t = float(k) / np;
        vec3 c = deck(t);
        vec3 tan = glm::normalize(deck(std::min(t + 0.01f, 1.0f)) - deck(std::max(t - 0.01f, 0.0f)));
        vec3 ac = across;
        vec3 yy = glm::cross(tan, ac);
        if (yy.y < 0) { ac = -ac; yy = -yy; }
        addBox(m, c, vec3(width * 0.5f, 0.035f, 0.13f), mat3(ac, yy, tan), MAT_PLANK);
    }
    const int CS = 60;
    for (int s = -1; s <= 1; s += 2) {
        vec3 o = across * (s * width * 0.5f);
        // stringers & handrail ropes
        std::vector<vec3> str, rail;
        std::vector<float> rs, rr;
        for (int k = 0; k <= CS; ++k) {
            float t = float(k) / CS;
            str.push_back(deck(t) + o - vec3(0, 0.08f, 0));
            rail.push_back(deck(t) + o + vec3(0, 1.05f, 0));
            rs.push_back(0.08f);
            rr.push_back(0.03f);
        }
        addTube(m, str, rs, 6, MAT_LOG, 1.0f, -1.0f, 0.3f);
        addTube(m, rail, rr, 4, MAT_CABLE, 1.0f, -1.0f, 0.3f);
        // towers
        vec3 po = across * (s * (width * 0.5f + 0.45f));
        vec3 ta = a + po + up * 7.5f, tb = b + po + up * 7.5f;
        addCylinder(m, a + po - up * 1.0f, ta + up * 0.3f, 0.2f, 8, MAT_LOG);
        addCylinder(m, b + po - up * 1.0f, tb + up * 0.3f, 0.2f, 8, MAT_LOG);
        // main cable
        float csag = sag + 6.4f;
        std::vector<vec3> cab;
        std::vector<float> cr;
        auto cableAt = [&](float t) { return glm::mix(ta, tb, t) - vec3(0, csag * 4.0f * t * (1.0f - t), 0); };
        for (int k = 0; k <= CS; ++k) {
            cab.push_back(cableAt(float(k) / CS));
            cr.push_back(0.055f);
        }
        addTube(m, cab, cr, 5, MAT_CABLE, 1.0f, -1.0f, 0.2f);
        // hangers
        int nh = int(L / 1.6f);
        for (int k = 1; k < nh; ++k) {
            float t = float(k) / nh;
            vec3 dp = deck(t) + o;
            vec3 cp = cableAt(t);
            cp = vec3(dp.x, cp.y, dp.z);
            if (cp.y - dp.y > 0.2f) addCylinder(m, dp, cp, 0.018f, 4, MAT_CABLE, false);
        }
        // anchors
        vec3 aa = a - dirH * 8.0f + po * 1.6f - up * 0.6f;
        vec3 ab = b + dirH * 8.0f + po * 1.6f - up * 0.6f;
        addCylinder(m, ta, aa, 0.05f, 5, MAT_CABLE, false);
        addCylinder(m, tb, ab, 0.05f, 5, MAT_CABLE, false);
        addBox(m, aa, vec3(0.5f, 0.4f, 0.5f), rotY(0.3f), MAT_STONE);
        addBox(m, ab, vec3(0.5f, 0.4f, 0.5f), rotY(0.7f), MAT_STONE);
    }
    // tower cross beams
    for (int e = 0; e < 2; ++e) {
        vec3 p = e ? b : a;
        vec3 l = p - across * (width * 0.5f + 0.45f), r = p + across * (width * 0.5f + 0.45f);
        addCylinder(m, l + up * 7.6f, r + up * 7.6f, 0.16f, 6, MAT_LOG);
        addCylinder(m, l + up * 2.4f, r + up * 2.4f, 0.13f, 6, MAT_LOG);
    }
}

std::vector<vec3> buildPylon(MeshData& m, vec3 base, float yaw, float H) {
    mat3 R = rotY(yaw);
    auto P = [&](vec3 l) { return base + R * l; };
    float waist = 0.72f * H;
    auto half = [&](float y) {
        if (y <= waist) return glm::mix(3.6f, 1.0f, std::pow(y / waist, 0.8f));
        return glm::mix(1.0f, 0.55f, (y - waist) / (H - waist));
    };
    std::vector<float> lv;
    for (float y = 0; y < waist - 0.1f; y += waist / 8.0f) lv.push_back(y);
    lv.push_back(waist);
    lv.push_back(waist + (H - waist) * 0.5f);
    lv.push_back(H);
    const vec2 cs[4] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
    auto corner = [&](int k, int c) { float hw = half(lv[k]); return P(vec3(cs[c].x * hw, lv[k], cs[c].y * hw)); };
    for (size_t k = 0; k + 1 < lv.size(); ++k)
        for (int c = 0; c < 4; ++c) {
            int c1 = (c + 1) & 3;
            addBeam(m, corner(int(k), c), corner(int(k + 1), c), 0.2f, 0.2f, MAT_METAL);
            addBeam(m, corner(int(k + 1), c), corner(int(k + 1), c1), 0.08f, 0.08f, MAT_METAL);
            addBeam(m, corner(int(k), c), corner(int(k + 1), c1), 0.06f, 0.06f, MAT_METAL);
            addBeam(m, corner(int(k), c1), corner(int(k + 1), c), 0.06f, 0.06f, MAT_METAL);
        }
    std::vector<vec3> attach;
    struct Arm { float y, L; };
    const Arm arms[2] = {{waist - 1.0f, 9.5f}, {waist + 5.5f, 7.0f}};
    for (const Arm& a : arms) {
        float hw = half(a.y);
        for (int s = -1; s <= 1; s += 2) {
            for (int z = -1; z <= 1; z += 2) {
                vec3 root = P(vec3(s * hw, a.y, z * 0.5f));
                vec3 tip = P(vec3(s * a.L, a.y, z * 0.12f));
                addBeam(m, root, tip, 0.12f, 0.12f, MAT_METAL);
                vec3 up = P(vec3(s * half(a.y + 2.4f), a.y + 2.4f, z * 0.4f));
                addBeam(m, up, tip, 0.09f, 0.09f, MAT_METAL);
            }
            for (float x = hw + 1.5f; x < a.L; x += 1.6f)
                addBeam(m, P(vec3(s * x, a.y, -0.4f)), P(vec3(s * x, a.y, 0.4f)), 0.05f, 0.05f, MAT_METAL);
            vec3 ins0 = P(vec3(s * (a.L - 0.3f), a.y, 0));
            vec3 ins1 = P(vec3(s * (a.L - 0.3f), a.y - 2.2f, 0));
            addCylinder(m, ins0, ins1, 0.13f, 8, MAT_GLASS);
            for (float t = 0.15f; t < 0.95f; t += 0.14f) {
                vec3 c = glm::mix(ins0, ins1, t);
                addCylinder(m, c - vec3(0, 0.03f, 0), c + vec3(0, 0.03f, 0), 0.24f, 8, MAT_GLASS);
            }
            attach.push_back(ins1);
        }
    }
    attach.push_back(P(vec3(0, H + 0.2f, 0)));
    return attach;
}

void buildCable(MeshData& m, vec3 a, vec3 b, float sag, float radius) {
    const int N = 32;
    std::vector<vec3> p;
    std::vector<float> r;
    for (int k = 0; k <= N; ++k) {
        float t = float(k) / N;
        p.push_back(glm::mix(a, b, t) - vec3(0, sag * 4.0f * t * (1.0f - t), 0));
        r.push_back(radius);
    }
    addTube(m, p, r, 4, MAT_CABLE, 1.0f, -1.0f, 0.1f);
}

void buildRuinTower(MeshData& m, const World& w, vec3 base, float R, float maxH, uint32_t seed) {
    Rng rng(seed);
    const float bh = 0.45f, bl = 0.95f, th = 0.9f;
    int n = int(2.0f * PI * R / bl);
    float seg = 2.0f * PI * R / n;
    float collapseA = rng.r(0, 2 * PI);
    float doorA = collapseA + PI * 0.8f;
    std::vector<float> colH(n);
    for (int j = 0; j < n; ++j) {
        float a = float(j) / n * 2 * PI;
        float hh = maxH * (0.75f + 0.25f * std::sin(j * 0.9f + seed)) * rng.r(0.88f, 1.0f);
        float da = std::abs(std::remainder(a - collapseA, 2 * PI));
        if (da < 1.0f) hh = std::min(hh, 2.5f + 9.0f * da);
        colH[j] = hh;
    }
    int courses = int(maxH / bh) + 1;
    for (int c = 0; c < courses; ++c) {
        float y = c * bh;
        float off = (c & 1) ? 0.5f : 0.0f;
        for (int j = 0; j < n; ++j) {
            float a = (j + off) / n * 2 * PI;
            if (y + bh > colH[j]) continue;
            float dd = std::abs(std::remainder(a - doorA, 2 * PI));
            if (c < 5 && dd < 0.17f) continue;
            if (c >= 18 && c <= 20 && (j % 7) == 3) continue;
            vec3 tg(-std::sin(a), 0, std::cos(a));
            vec3 up(0, 1, 0);
            mat3 Rb(tg, up, glm::cross(tg, up));
            Rb = Rb * rotY(rng.r(-0.02f, 0.02f));
            vec3 ctr = base + vec3(std::cos(a) * R, y + bh * 0.5f - 0.3f, std::sin(a) * R);
            addBox(m, ctr, vec3(seg * 0.5f * rng.r(0.93f, 0.99f), bh * 0.5f * 0.96f, th * 0.5f), Rb, MAT_STONE, glm::mix(0.6f, 1.0f, std::min(1.0f, y / 4.0f)));
        }
    }
    // fallen blocks
    for (int k = 0; k < 60; ++k) {
        float a = collapseA + rng.r(-1.0f, 1.0f);
        float d = R + rng.r(0.5f, 9.0f);
        vec2 p(base.x + std::cos(a) * d, base.z + std::sin(a) * d);
        float y = w.height(p.x, p.y);
        mat3 Rb = rotY(rng.r(0, 2 * PI)) * mat3(glm::rotate(mat4(1), rng.r(-0.4f, 0.4f), glm::normalize(vec3(rng.r(-1, 1), 0.01f, rng.r(-1, 1)))));
        addBox(m, vec3(p.x, y + 0.1f, p.y), vec3(0.45f, 0.22f, 0.4f) * rng.r(0.7f, 1.1f), Rb, MAT_STONE, 0.8f);
    }
    // broken wall running away from the tower
    vec3 wd = glm::normalize(vec3(std::cos(doorA + 0.9f), 0, std::sin(doorA + 0.9f)));
    for (float t = R + 0.3f; t < R + 16.0f; t += bl) {
        vec3 p = base + wd * t;
        float gy = w.height(p.x, p.z);
        float wh = std::max(0.5f, 3.2f - (t - R) * 0.18f + rng.r(-0.6f, 0.6f));
        int nc = int(wh / bh);
        vec3 up(0, 1, 0);
        mat3 Rb(wd, up, glm::cross(wd, up));
        for (int c = 0; c < nc; ++c)
            addBox(m, vec3(p.x, gy - 0.25f + c * bh + bh * 0.5f, p.z) + wd * ((c & 1) ? 0.45f : 0.0f), vec3(bl * 0.48f, bh * 0.48f, 0.4f), Rb, MAT_STONE, 0.85f);
    }
}

void buildPier(MeshData& m, vec3 shore, vec2 dir2, float length, float deckY) {
    vec3 dir = glm::normalize(vec3(dir2.x, 0, dir2.y));
    vec3 up(0, 1, 0);
    vec3 across = glm::normalize(glm::cross(up, dir));
    const float wdt = 2.2f;
    mat3 PR(across, up, glm::cross(across, up));
    for (float t = 0; t <= length; t += 0.26f) addBox(m, shore + dir * t + vec3(0, deckY - shore.y, 0), vec3(wdt * 0.5f, 0.04f, 0.115f), PR, MAT_PLANK);
    for (float t = 0.5f; t <= length; t += 2.6f)
        for (int s = -1; s <= 1; s += 2) {
            vec3 p = shore + dir * t + across * (s * (wdt * 0.5f - 0.1f));
            addCylinder(m, vec3(p.x, deckY - 3.0f, p.z), vec3(p.x, deckY + (t > length - 3.0f ? 0.6f : -0.05f), p.z), 0.12f, 7, MAT_LOG);
        }
    for (int s = -1; s <= 1; s += 2) {
        vec3 o = across * (s * (wdt * 0.5f - 0.1f));
        addCylinder(m, shore + o + vec3(0, deckY - shore.y - 0.2f, 0), shore + dir * length + o + vec3(0, deckY - shore.y - 0.2f, 0), 0.1f, 6, MAT_LOG);
    }
}

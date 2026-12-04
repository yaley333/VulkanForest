#include "meshgen.h"
#include "noise.h"
#include <map>

static const float PI = 3.14159265358979f;

// ---------------------------------------------------------------------------------------------
// Primitives
// ---------------------------------------------------------------------------------------------
void addBox(MeshData& m, vec3 c, vec3 h, const mat3& R, float mat, float ao) {
    struct Face { vec3 n, u, v; };
    static const Face faces[6] = {
        {{1, 0, 0}, {0, 0, -1}, {0, 1, 0}},  {{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}},
        {{0, 1, 0}, {1, 0, 0}, {0, 0, -1}},  {{0, -1, 0}, {1, 0, 0}, {0, 0, 1}},
        {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}},   {{0, 0, -1}, {-1, 0, 0}, {0, 1, 0}},
    };
    float rnd = hash2f(int(c.x * 13.0f), int(c.z * 7.0f + c.y * 3.0f), 77u);
    for (const Face& f : faces) {
        float hn = std::abs(glm::dot(f.n, h)), hu = std::abs(glm::dot(f.u, h)), hv = std::abs(glm::dot(f.v, h));
        uint32_t b = m.base();
        const float su[4] = {-1, 1, 1, -1}, sv[4] = {-1, -1, 1, 1};
        vec3 n = glm::normalize(R * f.n);
        for (int k = 0; k < 4; ++k) {
            vec3 lp = f.n * hn + f.u * (hu * su[k]) + f.v * (hv * sv[k]);
            Vertex vx;
            vx.pos = c + R * lp;
            vx.nrm = n;
            vx.uv = vec2(hu * su[k], hv * sv[k]) + vec2(c.x + c.z, c.y) * 0.37f;
            vx.data = vec4(ao, -1.0f, mat, rnd);
            m.v.push_back(vx);
        }
        m.quad(b, b + 1, b + 2, b + 3);
    }
}

void addBeam(MeshData& m, vec3 a, vec3 b, float w, float h, float mat) {
    vec3 d = b - a;
    float len = glm::length(d);
    if (len < 1e-4f) return;
    vec3 x = d / len;
    vec3 up = std::abs(x.y) < 0.95f ? vec3(0, 1, 0) : vec3(1, 0, 0);
    vec3 z = glm::normalize(glm::cross(x, up));
    vec3 y = glm::cross(z, x);
    addBox(m, (a + b) * 0.5f, vec3(len * 0.5f, h * 0.5f, w * 0.5f), mat3(x, y, z), mat);
}

void addCylinder(MeshData& m, vec3 a, vec3 b, float r, int sides, float mat, bool caps) {
    vec3 d = b - a;
    float len = glm::length(d);
    if (len < 1e-4f) return;
    vec3 ax = d / len;
    vec3 ref = std::abs(ax.y) < 0.9f ? vec3(0, 1, 0) : vec3(1, 0, 0);
    vec3 u = glm::normalize(glm::cross(ax, ref));
    vec3 w = glm::cross(ax, u);
    float rnd = hash2f(int(a.x * 11.0f + b.z), int(a.z * 5.0f + a.y * 7.0f), 91u);
    uint32_t b0 = m.base();
    for (int e = 0; e < 2; ++e) {
        for (int s = 0; s <= sides; ++s) {
            float an = float(s) / sides * 2.0f * PI;
            vec3 dir = u * std::cos(an) + w * std::sin(an);
            Vertex vx;
            vx.pos = (e ? b : a) + dir * r;
            vx.nrm = dir;
            vx.uv = vec2(e ? len : 0.0f, float(s) / sides * 2.0f * PI * r) + vec2(rnd * 3.0f, 0);
            vx.data = vec4(1.0f, -1.0f, mat, rnd);
            m.v.push_back(vx);
        }
    }
    for (int s = 0; s < sides; ++s) m.quad(b0 + s, b0 + s + 1, b0 + sides + 2 + s, b0 + sides + 1 + s);
    if (caps) {
        for (int e = 0; e < 2; ++e) {
            vec3 n = e ? ax : -ax;
            vec3 cpos = e ? b : a;
            uint32_t c0 = m.base();
            m.v.push_back({cpos, n, vec2(0.0f), vec4(1.0f, -1.0f, mat, rnd)});
            for (int s = 0; s <= sides; ++s) {
                float an = float(s) / sides * 2.0f * PI;
                vec3 dir = u * std::cos(an) + w * std::sin(an);
                m.v.push_back({cpos + dir * r, n, vec2(std::cos(an), std::sin(an)) * r, vec4(1.0f, -1.0f, mat, rnd)});
            }
            for (int s = 0; s < sides; ++s) m.tri(c0, c0 + 1 + s, c0 + 2 + s);
        }
    }
}

void addTube(MeshData& m, const std::vector<vec3>& pts, const std::vector<float>& radii, int sides, float mat,
             float ao, float flex, float seed) {
    size_t n = pts.size();
    if (n < 2) return;
    vec3 t0 = glm::normalize(pts[1] - pts[0]);
    vec3 ref = std::abs(t0.y) < 0.9f ? vec3(0, 1, 0) : vec3(1, 0, 0);
    vec3 nrm = glm::normalize(glm::cross(t0, ref));
    float vAcc = 0.0f;
    uint32_t b0 = m.base();
    for (size_t k = 0; k < n; ++k) {
        vec3 t;
        if (k == 0) t = pts[1] - pts[0];
        else if (k == n - 1) t = pts[k] - pts[k - 1];
        else t = pts[k + 1] - pts[k - 1];
        t = glm::normalize(t);
        nrm = glm::normalize(nrm - t * glm::dot(nrm, t));
        vec3 bin = glm::cross(t, nrm);
        if (k > 0) vAcc += glm::length(pts[k] - pts[k - 1]);
        float r = radii[k];
        float circ = 2.0f * PI * std::max(r, 0.04f);
        for (int s = 0; s <= sides; ++s) {
            float a = float(s) / sides * 2.0f * PI;
            vec3 dir = nrm * std::cos(a) + bin * std::sin(a);
            Vertex vx;
            vx.pos = pts[k] + dir * r;
            vx.nrm = dir;
            vx.uv = vec2(float(s) / sides * circ, vAcc);
            vx.data = vec4(ao, flex, mat, seed);
            m.v.push_back(vx);
        }
    }
    for (size_t k = 0; k + 1 < n; ++k)
        for (int s = 0; s < sides; ++s) {
            uint32_t a = b0 + uint32_t(k * (sides + 1) + s);
            m.quad(a, a + 1, a + sides + 2, a + sides + 1);
        }
}

// ---------------------------------------------------------------------------------------------
// Foliage cards
// ---------------------------------------------------------------------------------------------
struct Crown {
    vec3 c;
    vec3 r;
};

static void leafCard(MeshData& m, vec3 c, vec3 nCard, vec3 up, float hw, float hh, const Crown& cr, float layer,
                     float flex, float rv, float aoMul, float sphBlend = 0.75f) {
    vec3 b = up - nCard * glm::dot(up, nCard);
    if (glm::length(b) < 1e-3f) b = glm::cross(nCard, vec3(1, 0, 0));
    b = glm::normalize(b);
    vec3 t = glm::normalize(glm::cross(b, nCard));
    vec3 corners[4] = {c - t * hw - b * hh, c + t * hw - b * hh, c + t * hw + b * hh, c - t * hw + b * hh};
    const vec2 uvs[4] = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};
    uint32_t b0 = m.base();
    for (int k = 0; k < 4; ++k) {
        vec3 p = corners[k];
        vec3 e = (p - cr.c) / cr.r;
        float rl = glm::length(e);
        vec3 sph = glm::normalize(e / cr.r + vec3(0, 0.15f, 0));
        vec3 nc = glm::dot(nCard, sph) < 0 ? -nCard : nCard;
        vec3 N = glm::normalize(nc * (1.0f - sphBlend) + sph * sphBlend);
        float ao = glm::clamp(0.22f + 0.78f * smoothstepf(0.05f, 1.0f, rl), 0.0f, 1.0f);
        ao *= 0.65f + 0.35f * glm::clamp(e.y * 0.5f + 0.5f, 0.0f, 1.0f);
        ao *= aoMul;
        m.v.push_back({p, N, uvs[k], vec4(ao, flex, layer, rv)});
    }
    m.quad(b0, b0 + 1, b0 + 2, b0 + 3);
}

static vec3 bezier(vec3 a, vec3 b, vec3 c, float t) {
    float it = 1.0f - t;
    return a * it * it + b * 2.0f * it * t + c * t * t;
}

// Far LOD: a few big crossed cards with fully spherical normals
static void impostor(TreeModel& M, const Crown& cr, float layer, bool conifer, float trunkTop, float r0) {
    MeshData& lv = M.leaves[3];
    MeshData& bk = M.bark[3];
    if (trunkTop > 0.0f) {
        std::vector<vec3> pts = {vec3(0, 0, 0), vec3(0, trunkTop, 0)};
        std::vector<float> rad = {r0 * 1.2f, r0 * 0.6f};
        addTube(bk, pts, rad, 3, MAT_BARK, 0.8f, 0.0f, 0.5f);
    }
    for (int k = 0; k < 2; ++k) {
        vec3 n = k == 0 ? vec3(1, 0, 0) : vec3(0, 0, 1);
        if (conifer)
            leafCard(lv, cr.c, n, vec3(0, 1, 0), cr.r.x, cr.r.y, cr, layer, 0.3f, 0.5f, 1.0f, 1.0f);
        else
            leafCard(lv, cr.c, n, vec3(0, 1, 0), cr.r.x * 1.1f, cr.r.y * 1.15f, cr, layer, 0.3f, 0.5f, 1.0f, 1.0f);
    }
    if (!conifer) leafCard(lv, cr.c + vec3(0, cr.r.y * 0.25f, 0), vec3(0, 1, 0), vec3(0, 0, 1), cr.r.x, cr.r.z, cr, layer, 0.3f, 0.5f, 1.0f, 1.0f);
}

// ---------------------------------------------------------------------------------------------
// Broadleaf tree (clumped crown)
// ---------------------------------------------------------------------------------------------
TreeModel genBroadleaf(uint32_t seed, int layer, float sizeMul) {
    Rng rng(seed);
    TreeModel M;
    float H = rng.r(10.5f, 14.0f) * sizeMul;
    float crownBase = H * rng.r(0.28f, 0.38f);
    Crown cr;
    cr.c = vec3(0, crownBase + (H - crownBase) * 0.5f, 0);
    float rx = rng.r(3.8f, 5.0f) * sizeMul;
    cr.r = vec3(rx, (H - crownBase) * 0.55f, rx * rng.r(0.85f, 1.1f));
    float r0 = rng.r(0.26f, 0.38f) * sizeMul;
    float trunkTop = crownBase + (H - crownBase) * 0.55f;

    // trunk path with gentle wander
    std::vector<vec3> trunk;
    float lx = rng.r(-0.4f, 0.4f), lz = rng.r(-0.4f, 0.4f);
    const int TS = 10;
    for (int k = 0; k <= TS; ++k) {
        float f = float(k) / TS;
        float y = f * trunkTop;
        trunk.push_back(vec3(lx * f * f + 0.15f * std::sin(f * 5.0f + seed), y, lz * f * f + 0.15f * std::cos(f * 4.0f + seed)));
    }
    auto trunkAt = [&](float y) {
        float f = glm::clamp(y / trunkTop, 0.0f, 1.0f) * TS;
        int i = std::min(int(f), TS - 1);
        return glm::mix(trunk[i], trunk[i + 1], f - i);
    };

    // clusters in crown shell
    int nc = int(rng.r(30, 40));
    struct Cl { vec3 p; float r; };
    std::vector<Cl> cls;
    while ((int)cls.size() < nc) {
        vec3 d = rng.inSphere();
        float l = glm::length(d);
        if (l < 0.35f) continue;
        if (d.y < -0.55f && glm::length(vec2(d.x, d.z)) < 0.55f) continue;
        d = d / l * std::pow(l, 0.45f);  // push toward shell
        vec3 p = cr.c + d * cr.r * 0.82f;
        cls.push_back({p, rng.r(1.1f, 1.6f) * sizeMul});
    }
    // top cluster
    cls.push_back({cr.c + vec3(0, cr.r.y * 0.85f, 0), 1.4f * sizeMul});

    for (int lod = 0; lod < 3; ++lod) {
        MeshData& bark = M.bark[lod];
        MeshData& lv = M.leaves[lod];
        Rng lr(seed * 7 + 3);
        // trunk
        {
            std::vector<vec3> pts;
            std::vector<float> rad;
            int segs = lod == 0 ? TS : (lod == 1 ? 5 : 2);
            for (int k = 0; k <= segs; ++k) {
                float y = float(k) / segs * trunkTop;
                pts.push_back(trunkAt(y));
                float r = glm::mix(r0, r0 * 0.45f, y / trunkTop);
                r *= 1.0f + 0.7f * std::exp(-y * 2.5f);  // root flare
                rad.push_back(r);
            }
            addTube(bark, pts, rad, lod == 0 ? 10 : (lod == 1 ? 6 : 4), MAT_BARK, 0.9f, 0.0f, rng.f());
        }
        // branches
        int bi = 0;
        for (const Cl& c : cls) {
            ++bi;
            if (lod == 2 && (bi % 4) != 0) continue;
            float ya = glm::clamp(c.p.y - lr.r(1.5f, 3.5f), crownBase * 0.85f, trunkTop * 0.98f);
            vec3 A = trunkAt(ya);
            vec3 toC = c.p - A;
            float len = glm::length(toC);
            vec3 mid = A + toC * 0.35f + vec3(0, len * 0.25f, 0);
            std::vector<vec3> pts;
            std::vector<float> rad;
            int segs = lod == 0 ? 5 : (lod == 1 ? 3 : 2);
            float rb = glm::clamp(0.05f + len * 0.022f, 0.05f, r0 * 0.55f);
            for (int k = 0; k <= segs; ++k) {
                float t = float(k) / segs;
                pts.push_back(bezier(A, mid, c.p, t * 0.92f));
                rad.push_back(glm::mix(rb, rb * 0.3f, t));
            }
            addTube(bark, pts, rad, lod == 0 ? 6 : (lod == 1 ? 4 : 3), MAT_BARK, 0.6f, 0.15f, lr.f());
            if (lod == 0) {
                for (int tw = 0; tw < 3; ++tw) {
                    vec3 e = c.p + lr.dir() * c.r * 0.8f;
                    std::vector<vec3> tp = {c.p - glm::normalize(toC) * 0.4f, glm::mix(c.p, e, 0.5f) + vec3(0, 0.15f, 0), e};
                    std::vector<float> tr = {rb * 0.35f, rb * 0.2f, 0.012f};
                    addTube(bark, tp, tr, 3, MAT_BARK, 0.5f, 0.4f, lr.f());
                }
            }
        }
        // leaves
        int cards = lod == 0 ? 15 : (lod == 1 ? 6 : 2);
        float half = lod == 0 ? 0.78f : (lod == 1 ? 1.15f : 2.2f);
        float lyr = lod == 2 ? float(LEAF_DENSE) : float(layer);
        int ci = 0;
        for (const Cl& c : cls) {
            if (lod == 2 && ((ci++) & 1)) continue;
            vec3 out = glm::normalize((c.p - cr.c) / cr.r + vec3(0, 0.2f, 0));
            for (int k = 0; k < cards; ++k) {
                vec3 pc = c.p + lr.inSphere() * c.r * (lod == 2 ? 0.3f : 0.85f);
                vec3 n = glm::normalize(lr.dir() + out * 0.7f);
                vec3 up = glm::normalize(out + lr.dir() * 0.6f + vec3(0, 0.4f, 0));
                float s = half * lr.r(0.8f, 1.2f) * c.r / 1.35f;
                leafCard(lv, pc, n, up, s, s, cr, lyr, 1.0f, lr.f(), 1.0f);
            }
        }
    }
    impostor(M, cr, float(LEAF_DENSE), false, trunkTop, r0);
    M.height = H + 1.0f;
    M.radius = std::max(glm::length(vec2(cr.r.x, cr.r.z)) + 1.5f, H * 0.6f);
    return M;
}

// ---------------------------------------------------------------------------------------------
// Conifer (spruce-like)
// ---------------------------------------------------------------------------------------------
TreeModel genConifer(uint32_t seed) {
    Rng rng(seed);
    TreeModel M;
    float H = rng.r(17.0f, 25.0f);
    float r0 = rng.r(0.28f, 0.4f);
    float y0 = H * rng.r(0.1f, 0.18f);
    float maxL = H * rng.r(0.2f, 0.25f);
    Crown cr;
    cr.c = vec3(0, (y0 + H) * 0.5f, 0);
    cr.r = vec3(maxL, (H - y0) * 0.5f, maxL);

    for (int lod = 0; lod < 3; ++lod) {
        MeshData& bark = M.bark[lod];
        MeshData& lv = M.leaves[lod];
        Rng lr(seed * 13 + 5);
        {
            std::vector<vec3> pts;
            std::vector<float> rad;
            int segs = lod == 0 ? 8 : (lod == 1 ? 4 : 2);
            for (int k = 0; k <= segs; ++k) {
                float f = float(k) / segs;
                float y = f * H;
                pts.push_back(vec3(0.08f * std::sin(f * 6.0f + seed), y, 0.08f * std::cos(f * 5.0f + seed)));
                float r = glm::mix(r0, 0.03f, f);
                r *= 1.0f + 0.6f * std::exp(-y * 2.0f);
                rad.push_back(r);
            }
            addTube(bark, pts, rad, lod == 0 ? 8 : (lod == 1 ? 5 : 4), MAT_BARK, 0.8f, 0.0f, rng.f());
        }
        float step = lod == 0 ? 0.42f : (lod == 1 ? 0.85f : 1.7f);
        int nb = lod == 0 ? 7 : (lod == 1 ? 5 : 4);
        float sizeMul = lod == 0 ? 1.0f : (lod == 1 ? 1.15f : 1.3f);
        float y = y0;
        int whorl = 0;
        while (y < H - 0.5f) {
            float f = (H - y) / (H - y0);  // 1 at bottom, 0 at top
            float L = maxL * (0.12f + 0.88f * std::pow(f, 0.9f)) * lr.r(0.85f, 1.1f);
            float az0 = lr.r(0, 2 * PI);
            for (int b = 0; b < nb; ++b) {
                float az = az0 + b * 2 * PI / nb + lr.r(-0.25f, 0.25f);
                float droop = glm::mix(-0.08f, -0.5f, f);
                vec3 dir = glm::normalize(vec3(std::cos(az), droop, std::sin(az)));
                vec3 basep = vec3(0, y, 0) + vec3(dir.x, 0, dir.z) * 0.1f;
                vec3 center = basep + dir * L * 0.5f;
                vec3 side = glm::normalize(glm::cross(dir, vec3(0, 1, 0)));
                vec3 upn = glm::normalize(glm::cross(side, dir));
                float hh = L * 0.55f * sizeMul, hw = L * 0.38f * sizeMul;
                int ncards = lod == 2 ? 1 : 2;
                for (int c = 0; c < ncards; ++c) {
                    float tilt = ncards == 1 ? 0.0f : (c == 0 ? 0.55f : -0.55f);
                    vec3 n = glm::normalize(upn * std::cos(tilt) + side * std::sin(tilt));
                    // cone-shaped normals
                    uint32_t b0 = lv.base();
                    leafCard(lv, center, n, dir, hw, hh, cr, float(LEAF_NEEDLE), 0.7f, lr.f(), 1.0f, 0.0f);
                    for (uint32_t k = b0; k < lv.base(); ++k) {
                        Vertex& vx = lv.v[k];
                        vec2 rxz(vx.pos.x, vx.pos.z);
                        float rl = glm::length(rxz);
                        vec2 d2 = rl > 1e-3f ? rxz / rl : vec2(0);
                        vec3 coneN = glm::normalize(vec3(d2.x, 0.55f, d2.y));
                        vx.nrm = glm::normalize(coneN * 0.75f + vx.nrm * 0.25f * (glm::dot(vx.nrm, coneN) < 0 ? -1.0f : 1.0f));
                        float maxR = maxL * (0.12f + 0.88f * std::pow(glm::clamp((H - vx.pos.y) / (H - y0), 0.0f, 1.0f), 0.9f)) + 0.3f;
                        float ao = 0.25f + 0.75f * smoothstepf(0.0f, 1.0f, rl / maxR);
                        ao *= 0.6f + 0.4f * glm::clamp((vx.pos.y - y0) / (H - y0), 0.0f, 1.0f);
                        vx.data.x = ao;
                    }
                }
            }
            y += step * lr.r(0.85f, 1.15f);
            ++whorl;
        }
        // leader tip
        for (int c = 0; c < 2; ++c) {
            vec3 n = c == 0 ? vec3(1, 0, 0) : vec3(0, 0, 1);
            leafCard(lv, vec3(0, H - 0.4f, 0), n, vec3(0, 1, 0), 0.35f, 0.7f, cr, float(LEAF_NEEDLE), 0.7f, lr.f(), 1.0f, 0.3f);
        }
    }
    {
        Crown ic;
        ic.c = vec3(0, (y0 + H) * 0.5f, 0);
        ic.r = vec3(maxL * 1.1f, (H - y0) * 0.5f + 0.5f, maxL * 1.1f);
        impostor(M, ic, float(LEAF_NEEDLE), true, H * 0.5f, r0);
    }
    M.height = H + 0.5f;
    M.radius = std::max(maxL * 1.3f, H * 0.55f);
    return M;
}

// ---------------------------------------------------------------------------------------------
// Bush
// ---------------------------------------------------------------------------------------------
TreeModel genBush(uint32_t seed, int layer) {
    Rng rng(seed);
    TreeModel M;
    Crown cr;
    cr.c = vec3(0, 1.0f, 0);
    cr.r = vec3(rng.r(1.6f, 2.1f), 1.1f, rng.r(1.6f, 2.1f));
    int nc = int(rng.r(8, 12));
    std::vector<vec3> cls;
    for (int i = 0; i < nc; ++i) {
        vec3 d = rng.inSphere();
        d.y = std::abs(d.y) * 0.8f;
        cls.push_back(cr.c + d * cr.r * 0.7f - vec3(0, 0.2f, 0));
    }
    for (int lod = 0; lod < 3; ++lod) {
        Rng lr(seed * 3 + 1);
        if (lod < 2) {
            for (size_t i = 0; i < cls.size(); i += (lod == 0 ? 1 : 3)) {
                vec3 b(lr.r(-0.2f, 0.2f), 0, lr.r(-0.2f, 0.2f));
                std::vector<vec3> p = {b, glm::mix(b, cls[i], 0.5f) + vec3(0, 0.2f, 0), cls[i]};
                std::vector<float> r = {0.05f, 0.035f, 0.015f};
                addTube(M.bark[lod], p, r, 3, MAT_BARK, 0.5f, 0.3f, lr.f());
            }
        }
        int cards = lod == 0 ? 11 : (lod == 1 ? 5 : 2);
        float half = lod == 0 ? 0.6f : (lod == 1 ? 0.85f : 1.2f);
        for (const vec3& c : cls) {
            vec3 out = glm::normalize((c - cr.c) / cr.r + vec3(0, 0.3f, 0));
            for (int k = 0; k < cards; ++k) {
                vec3 pc = c + lr.inSphere() * 0.8f;
                pc.y = std::max(pc.y, 0.25f);
                vec3 n = glm::normalize(lr.dir() + out * 0.6f);
                float s = half * lr.r(0.8f, 1.2f);
                leafCard(M.leaves[lod], pc, n, glm::normalize(out + vec3(0, 0.5f, 0)), s, s, cr,
                         lod == 2 ? float(LEAF_DENSE) : float(layer), 1.0f, lr.f(), 1.0f);
            }
        }
    }
    {
        Crown ic = cr;
        ic.r = cr.r * 1.05f;
        impostor(M, ic, float(LEAF_DENSE), false, 0.0f, 0.0f);
    }
    M.height = 2.6f;
    M.radius = 2.6f;
    return M;
}

// ---------------------------------------------------------------------------------------------
// Rock
// ---------------------------------------------------------------------------------------------
MeshData genRock(uint32_t seed, int subdiv) {
    Rng rng(seed);
    const float t = (1.0f + std::sqrt(5.0f)) / 2.0f;
    std::vector<vec3> P = {{-1, t, 0}, {1, t, 0}, {-1, -t, 0}, {1, -t, 0}, {0, -1, t}, {0, 1, t},
                           {0, -1, -t}, {0, 1, -t}, {t, 0, -1}, {t, 0, 1}, {-t, 0, -1}, {-t, 0, 1}};
    for (auto& p : P) p = glm::normalize(p);
    std::vector<uint32_t> I = {0, 11, 5, 0, 5, 1, 0, 1, 7, 0, 7, 10, 0, 10, 11, 1, 5, 9, 5, 11, 4, 11, 10, 2, 10, 7, 6, 7, 1, 8,
                               3, 9, 4, 3, 4, 2, 3, 2, 6, 3, 6, 8, 3, 8, 9, 4, 9, 5, 2, 4, 11, 6, 2, 10, 8, 6, 7, 9, 8, 1};
    for (int s = 0; s < subdiv; ++s) {
        std::map<uint64_t, uint32_t> cache;
        auto mid = [&](uint32_t a, uint32_t b) {
            uint64_t key = a < b ? (uint64_t(a) << 32 | b) : (uint64_t(b) << 32 | a);
            auto it = cache.find(key);
            if (it != cache.end()) return it->second;
            P.push_back(glm::normalize(P[a] + P[b]));
            uint32_t id = uint32_t(P.size() - 1);
            cache[key] = id;
            return id;
        };
        std::vector<uint32_t> NI;
        for (size_t k = 0; k < I.size(); k += 3) {
            uint32_t a = I[k], b = I[k + 1], c = I[k + 2];
            uint32_t ab = mid(a, b), bc = mid(b, c), ca = mid(c, a);
            uint32_t tris[12] = {a, ab, ca, b, bc, ab, c, ca, bc, ab, bc, ca};
            NI.insert(NI.end(), tris, tris + 12);
        }
        I.swap(NI);
    }
    vec3 scale(rng.r(0.9f, 1.2f), rng.r(0.55f, 0.85f), rng.r(0.75f, 1.05f));
    struct Plane { vec3 n; float d; };
    std::vector<Plane> planes;
    for (int k = 0; k < 9; ++k) planes.push_back({rng.dir(), rng.r(0.62f, 0.88f)});
    for (auto& p : P) {
        vec3 q = p;
        for (auto& pl : planes) {
            float d = glm::dot(q, pl.n);
            if (d > pl.d) q -= pl.n * (d - pl.d) * 0.85f;
        }
        q *= 1.0f + 0.07f * valueNoise3(p * 3.0f, seed) + 0.03f * valueNoise3(p * 8.0f, seed + 1);
        q *= scale;
        q.y = std::max(q.y, -0.35f);
        p = q;
    }
    std::vector<vec3> N(P.size(), vec3(0));
    for (size_t k = 0; k < I.size(); k += 3) {
        vec3 a = P[I[k]], b = P[I[k + 1]], c = P[I[k + 2]];
        vec3 n = glm::cross(b - a, c - a);
        N[I[k]] += n; N[I[k + 1]] += n; N[I[k + 2]] += n;
    }
    MeshData m;
    float rv = rng.f();
    for (size_t k = 0; k < P.size(); ++k) {
        vec3 n = glm::normalize(N[k]);
        // make normals point outward
        if (glm::dot(n, P[k]) < 0) n = -n;
        float ao = glm::clamp(0.55f + 0.45f * (P[k].y + 0.35f) / 1.0f, 0.4f, 1.0f);
        m.v.push_back({P[k], n, vec2(0), vec4(ao, -1.0f, float(MAT_ROCK), rv)});
    }
    m.i = I;
    return m;
}

// ---------------------------------------------------------------------------------------------
// Textures
// ---------------------------------------------------------------------------------------------
namespace {
struct Canvas {
    int S;
    std::vector<vec4> px;
    explicit Canvas(int s) : S(s), px(size_t(s) * s, vec4(0)) {}
    void blend(int x, int y, vec3 c, float a) {
        if (x < 0 || y < 0 || x >= S || y >= S || a <= 0) return;
        vec4& d = px[size_t(y) * S + x];
        float ao = a + d.a * (1 - a);
        vec3 rgb = (c * a + vec3(d) * d.a * (1 - a)) / std::max(ao, 1e-5f);
        d = vec4(rgb, ao);
    }
};

void drawLine(Canvas& cv, vec2 a, vec2 b, float w0, float w1, vec3 col) {
    float S = float(cv.S);
    vec2 A = a * S, B = b * S;
    float wm = std::max(w0, w1);
    int x0 = int(std::floor(std::min(A.x, B.x) - wm - 1)), x1 = int(std::ceil(std::max(A.x, B.x) + wm + 1));
    int y0 = int(std::floor(std::min(A.y, B.y) - wm - 1)), y1 = int(std::ceil(std::max(A.y, B.y) + wm + 1));
    vec2 ab = B - A;
    float l2 = std::max(glm::dot(ab, ab), 1e-6f);
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            vec2 p(x + 0.5f, y + 0.5f);
            float t = glm::clamp(glm::dot(p - A, ab) / l2, 0.0f, 1.0f);
            float d = glm::length(p - (A + ab * t));
            float w = glm::mix(w0, w1, t) * 0.5f;
            float cov = glm::clamp(w - d + 0.5f, 0.0f, 1.0f);
            if (cov > 0) cv.blend(x, y, col * (0.85f + 0.3f * (1.0f - d / std::max(w, 0.5f))), cov);
        }
}

void drawLeaf(Canvas& cv, vec2 base, vec2 dir, float len, float wid, vec3 col, float roundness) {
    float S = float(cv.S);
    vec2 perp(-dir.y, dir.x);
    vec2 corners[4] = {base + perp * wid, base - perp * wid, base + dir * len + perp * wid, base + dir * len - perp * wid};
    vec2 mn(1e9f), mx(-1e9f);
    for (auto& c : corners) { mn = glm::min(mn, c); mx = glm::max(mx, c); }
    int x0 = int(mn.x * S) - 1, x1 = int(mx.x * S) + 1, y0 = int(mn.y * S) - 1, y1 = int(mx.y * S) + 1;
    float pxLen = len * S, pxWid = wid * S;
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            vec2 p((x + 0.5f) / S, (y + 0.5f) / S);
            vec2 rel = p - base;
            float u = glm::dot(rel, dir) / len;
            float v = glm::dot(rel, perp) / wid;
            if (u < -0.05f || u > 1.05f) continue;
            float uc = glm::clamp(u, 0.0f, 1.0f);
            float hw = std::pow(std::sin(PI * std::pow(uc, roundness)), 0.65f);
            float edge = (hw - std::abs(v)) * pxWid;
            float endc = std::min(u, 1.0f - u) * pxLen;
            float cov = glm::clamp(edge + 0.5f, 0.0f, 1.0f) * glm::clamp(endc + 0.5f, 0.0f, 1.0f);
            if (cov <= 0) continue;
            float s = 0.8f + 0.28f * u - 0.18f * std::abs(v);
            if (std::abs(v) < 0.06f) s *= 1.18f;
            float vein = std::abs(std::fmod(u * 7.0f - std::abs(v) * 2.5f + 10.0f, 1.0f) - 0.5f);
            if (vein < 0.06f && std::abs(v) < hw * 0.85f) s *= 1.08f;
            s *= glm::mix(0.82f, 1.0f, smoothstepf(0.0f, 0.3f, hw - std::abs(v)));
            cv.blend(x, y, glm::clamp(col * s, vec3(0), vec3(1)), cov);
        }
}

vec2 rot2(vec2 d, float a) {
    float c = std::cos(a), s = std::sin(a);
    return vec2(d.x * c - d.y * s, d.x * s + d.y * c);
}

void paintBroad(Canvas& cv, Rng& rng, bool small) {
    vec2 root(0.5f, 0.98f);
    int twigs = small ? 7 : 6;
    vec3 twigCol(0.30f, 0.24f, 0.17f);
    struct LeafD { vec2 b, d; float len, wid; vec3 col; };
    std::vector<LeafD> leaves;
    for (int t = 0; t < twigs; ++t) {
        float ang = glm::mix(-1.25f, 1.25f, (t + rng.r(0.2f, 0.8f)) / twigs);
        vec2 d(std::sin(ang), -std::cos(ang));
        float L = rng.r(0.5f, 0.66f);
        if (std::abs(ang) > 0.9f) L *= 0.8f;
        float curve = rng.r(-0.6f, 0.6f);
        const int SEG = 10;
        std::vector<vec2> pts;
        vec2 p = root;
        for (int k = 0; k <= SEG; ++k) {
            pts.push_back(p);
            vec2 dd = rot2(d, curve * float(k) / SEG);
            p += dd * (L / SEG);
        }
        for (int k = 0; k < SEG; ++k)
            drawLine(cv, pts[k], pts[k + 1], glm::mix(3.2f, 1.0f, float(k) / SEG), glm::mix(3.2f, 1.0f, float(k + 1) / SEG), twigCol);
        int nl = small ? 12 : 8;
        for (int l = 0; l < nl; ++l) {
            float f = 0.2f + 0.8f * (l + rng.r(0.0f, 0.5f)) / nl;
            int k = std::min(int(f * SEG), SEG - 1);
            vec2 bp = glm::mix(pts[k], pts[k + 1], f * SEG - k);
            vec2 td = glm::normalize(pts[k + 1] - pts[k]);
            float side = (l & 1) ? 1.0f : -1.0f;
            vec2 ld = rot2(td, side * rng.r(0.6f, 1.0f));
            float len = (small ? rng.r(0.075f, 0.105f) : rng.r(0.12f, 0.165f)) * (1.0f - 0.25f * f);
            float g = rng.r(0, 1);
            vec3 c = small ? glm::mix(vec3(0.27f, 0.36f, 0.10f), vec3(0.36f, 0.42f, 0.13f), g)
                           : glm::mix(vec3(0.17f, 0.27f, 0.08f), vec3(0.29f, 0.36f, 0.11f), g);
            if (rng.f() < 0.12f) c *= 0.75f;
            vec2 pb = bp + ld * 0.012f;
            drawLine(cv, bp, pb, 1.4f, 1.0f, twigCol * 1.2f);
            leaves.push_back({pb, ld, len, len * (small ? 0.36f : 0.27f), c});
        }
        vec2 tipd = glm::normalize(pts[SEG] - pts[SEG - 1]);
        float len = small ? 0.1f : 0.16f;
        leaves.push_back({pts[SEG], tipd, len, len * (small ? 0.36f : 0.27f),
                          small ? vec3(0.33f, 0.41f, 0.12f) : vec3(0.24f, 0.33f, 0.10f)});
    }
    // shuffle draw order slightly so overlaps look natural
    for (size_t i = leaves.size(); i > 1; --i) std::swap(leaves[i - 1], leaves[rng.u32() % i]);
    for (auto& l : leaves) drawLeaf(cv, l.b, l.d, l.len, l.wid, l.col, small ? 1.0f : 0.8f);
}

void paintNeedles(Canvas& cv, Rng& rng) {
    vec3 stemCol(0.25f, 0.20f, 0.13f);
    auto branch = [&](vec2 a, vec2 dir, float L, float needleLen, float w) {
        const int SEG = 24;
        vec2 p = a;
        for (int k = 0; k < SEG; ++k) {
            vec2 q = p + dir * (L / SEG);
            drawLine(cv, p, q, glm::mix(w, w * 0.4f, float(k) / SEG), glm::mix(w, w * 0.4f, float(k + 1) / SEG), stemCol);
            p = q;
        }
        int nn = int(L * cv.S / 2.2f);
        for (int k = 0; k < nn; ++k) {
            float f = float(k) / nn;
            vec2 bp = a + dir * L * f;
            for (int s = -1; s <= 1; s += 2) {
                vec2 nd = rot2(dir, s * rng.r(0.7f, 1.1f));
                float nl = needleLen * (1.0f - 0.45f * f) * rng.r(0.8f, 1.15f);
                vec3 c = glm::mix(vec3(0.10f, 0.20f, 0.11f), vec3(0.18f, 0.29f, 0.15f), rng.f());
                if (f > 0.85f) c = glm::mix(c, vec3(0.28f, 0.38f, 0.16f), 0.5f);
                drawLine(cv, bp, bp + nd * nl, 1.7f, 0.9f, c);
            }
        }
    };
    vec2 root(0.5f, 0.99f);
    branch(root, vec2(0, -1), 0.95f, 0.085f, 4.0f);
    for (int k = 0; k < 7; ++k) {
        float f = 0.12f + k * 0.11f;
        vec2 bp = root + vec2(0, -1) * 0.95f * f;
        for (int s = -1; s <= 1; s += 2) {
            vec2 d = rot2(vec2(0, -1), s * rng.r(0.6f, 0.85f));
            float L = (0.42f - 0.34f * f) * rng.r(0.85f, 1.1f);
            branch(bp, d, L, 0.06f, 2.0f);
        }
    }
}

void paintDense(Canvas& cv, Rng& rng) {
    vec3 twigCol(0.28f, 0.22f, 0.15f);
    for (int t = 0; t < 9; ++t) {
        float a = rng.r(0, 2 * PI);
        vec2 c(0.5f, 0.5f);
        drawLine(cv, c, c + vec2(std::cos(a), std::sin(a)) * 0.38f, 2.5f, 1.0f, twigCol);
    }
    for (int i = 0; i < 190; ++i) {
        float r = 0.42f * std::sqrt(rng.f());
        float a = rng.r(0, 2 * PI);
        vec2 b = vec2(0.5f) + vec2(std::cos(a), std::sin(a)) * r;
        vec2 d = rot2(vec2(std::cos(a), std::sin(a)), rng.r(-1.2f, 1.2f));
        float len = rng.r(0.075f, 0.12f);
        float g = rng.f();
        vec3 c = glm::mix(vec3(0.15f, 0.24f, 0.07f), vec3(0.28f, 0.35f, 0.11f), g);
        c *= glm::mix(0.7f, 1.05f, float(i) / 190.0f);  // later leaves (on top) brighter
        drawLeaf(cv, b, d, len, len * 0.3f, c, 0.8f);
    }
}

void finalizeLayer(Canvas& cv) {
    vec3 sum(0);
    float n = 0;
    for (auto& p : cv.px)
        if (p.a > 0.5f) { sum += vec3(p); n += 1; }
    vec3 avg = n > 0 ? sum / n : vec3(0.2f, 0.3f, 0.1f);
    for (auto& p : cv.px) {
        if (p.a < 1.0f) {
            float a = p.a;
            p = vec4(glm::mix(avg, vec3(p), a), a);
        }
    }
}

float coverage(const std::vector<vec4>& px, float scale) {
    size_t c = 0;
    for (auto& p : px)
        if (p.a * scale > 0.5f) ++c;
    return float(c) / float(px.size());
}
}  // namespace

std::vector<uint8_t> genFoliageTextures(int S, int layers, int& mips) {
    mips = 0;
    for (int s = S; s >= 1; s >>= 1) ++mips;
    std::vector<std::vector<std::vector<vec4>>> lvl(mips, std::vector<std::vector<vec4>>(layers));
    for (int L = 0; L < layers; ++L) {
        Canvas cv(S);
        Rng rng(1000 + L * 77);
        if (L == LEAF_BROAD) paintBroad(cv, rng, false);
        else if (L == LEAF_SMALL) paintBroad(cv, rng, true);
        else if (L == LEAF_NEEDLE) paintNeedles(cv, rng);
        else paintDense(cv, rng);
        finalizeLayer(cv);
        lvl[0][L] = cv.px;
        float c0 = coverage(cv.px, 1.0f);
        for (int m = 1; m < mips; ++m) {
            int ps = S >> (m - 1), s = S >> m;
            std::vector<vec4> out(size_t(s) * s);
            auto& prev = lvl[m - 1][L];
            for (int y = 0; y < s; ++y)
                for (int x = 0; x < s; ++x) {
                    vec4 a = prev[size_t(2 * y) * ps + 2 * x], b = prev[size_t(2 * y) * ps + std::min(2 * x + 1, ps - 1)];
                    vec4 c = prev[size_t(std::min(2 * y + 1, ps - 1)) * ps + 2 * x];
                    vec4 d = prev[size_t(std::min(2 * y + 1, ps - 1)) * ps + std::min(2 * x + 1, ps - 1)];
                    out[size_t(y) * s + x] = (a + b + c + d) * 0.25f;
                }
            // preserve alpha-test coverage
            if (s >= 4) {
                float lo = 0.5f, hi = 4.0f;
                for (int it = 0; it < 14; ++it) {
                    float mid = 0.5f * (lo + hi);
                    if (coverage(out, mid) < c0) lo = mid; else hi = mid;
                }
                float sc = 0.5f * (lo + hi);
                for (auto& p : out) p.a = std::min(1.0f, p.a * sc);
            }
            lvl[m][L] = std::move(out);
        }
    }
    std::vector<uint8_t> data;
    for (int m = 0; m < mips; ++m)
        for (int L = 0; L < layers; ++L)
            for (auto& p : lvl[m][L]) {
                vec4 q = glm::clamp(p, vec4(0), vec4(1));
                data.push_back(uint8_t(q.r * 255 + 0.5f));
                data.push_back(uint8_t(q.g * 255 + 0.5f));
                data.push_back(uint8_t(q.b * 255 + 0.5f));
                data.push_back(uint8_t(q.a * 255 + 0.5f));
            }
    return data;
}

std::vector<uint8_t> genNoiseTexture(int S, int& mips) {
    Perlin pn;
    pn.seed(4242);
    std::vector<float> ch[4];
    for (auto& c : ch) c.resize(size_t(S) * S);
    // worley feature points
    const int WP = 16;
    std::vector<vec2> fp(WP * WP);
    Rng rng(99);
    for (auto& p : fp) p = vec2(rng.f(), rng.f());
    parallelFor(S, [&](int y) {
        for (int x = 0; x < S; ++x) {
            float u = float(x) / S, v = float(y) / S;
            size_t i = size_t(y) * S + x;
            ch[0][i] = pn.fbmPeriodic(u * 8, v * 8, 8, 5);
            ch[1][i] = pn.fbmPeriodic(u * 16 + 0.37f * 16, v * 16, 16, 4);
            float gx = u * WP, gy = v * WP;
            int cx = int(gx), cy = int(gy);
            float best = 9;
            for (int oy = -1; oy <= 1; ++oy)
                for (int ox = -1; ox <= 1; ++ox) {
                    int nx = cx + ox, ny = cy + oy;
                    int wx = (nx % WP + WP) % WP, wy = (ny % WP + WP) % WP;
                    vec2 f = vec2(nx, ny) + fp[wy * WP + wx];
                    best = std::min(best, glm::length(f - vec2(gx, gy)));
                }
            ch[2][i] = 1.0f - best;
            ch[3][i] = pn.fbmPeriodic(u * 32 + 5.0f * 32, v * 32, 32, 3);
        }
    });
    for (auto& c : ch) {
        float mn = 1e9f, mx = -1e9f;
        for (float f : c) { mn = std::min(mn, f); mx = std::max(mx, f); }
        for (float& f : c) f = (f - mn) / std::max(mx - mn, 1e-6f);
    }
    mips = 0;
    for (int s = S; s >= 1; s >>= 1) ++mips;
    std::vector<uint8_t> data;
    std::vector<vec4> cur(size_t(S) * S);
    for (size_t i = 0; i < cur.size(); ++i) cur[i] = vec4(ch[0][i], ch[1][i], ch[2][i], ch[3][i]);
    int s = S;
    for (int m = 0; m < mips; ++m) {
        for (auto& p : cur)
            for (int k = 0; k < 4; ++k) data.push_back(uint8_t(glm::clamp(p[k], 0.0f, 1.0f) * 255 + 0.5f));
        if (s == 1) break;
        int ns = s / 2;
        std::vector<vec4> nx(size_t(ns) * ns);
        for (int y = 0; y < ns; ++y)
            for (int x = 0; x < ns; ++x)
                nx[size_t(y) * ns + x] = (cur[size_t(2 * y) * s + 2 * x] + cur[size_t(2 * y) * s + 2 * x + 1] +
                                          cur[size_t(2 * y + 1) * s + 2 * x] + cur[size_t(2 * y + 1) * s + 2 * x + 1]) * 0.25f;
        cur.swap(nx);
        s = ns;
    }
    return data;
}

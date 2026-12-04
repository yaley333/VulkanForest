#pragma once
#include "common.h"

// data: x = ambient occlusion, y = wind flex (<0 : static, no wind),
//       z = material id (meshes) or texture layer (foliage), w = random value
struct Vertex {
    vec3 pos;
    vec3 nrm;
    vec2 uv;
    vec4 data;
};

struct MeshData {
    std::vector<Vertex> v;
    std::vector<uint32_t> i;
    uint32_t base() const { return uint32_t(v.size()); }
    void tri(uint32_t a, uint32_t b, uint32_t c) { i.push_back(a); i.push_back(b); i.push_back(c); }
    void quad(uint32_t a, uint32_t b, uint32_t c, uint32_t d) { tri(a, b, c); tri(a, c, d); }
    void append(const MeshData& o) {
        uint32_t b = base();
        v.insert(v.end(), o.v.begin(), o.v.end());
        for (uint32_t k : o.i) i.push_back(k + b);
    }
};

enum Material : int {
    MAT_BARK = 0, MAT_ROCK = 1, MAT_LOG = 2, MAT_STONE = 3, MAT_ROOF = 4,
    MAT_METAL = 5, MAT_PLANK = 6, MAT_GLASS = 7, MAT_DARKWOOD = 8, MAT_CABLE = 9
};

enum FoliageLayer : int { LEAF_BROAD = 0, LEAF_SMALL = 1, LEAF_NEEDLE = 2, LEAF_DENSE = 3, FOLIAGE_LAYERS = 4 };

struct TreeModel {
    static const int LODS = 4;
    MeshData bark[LODS];
    MeshData leaves[LODS];
    float height = 10.0f;
    float radius = 5.0f;  // bounding radius around (0, height/2, 0)
};

TreeModel genBroadleaf(uint32_t seed, int leafLayer, float sizeMul);
TreeModel genConifer(uint32_t seed);
TreeModel genBush(uint32_t seed, int leafLayer);
MeshData genRock(uint32_t seed, int subdiv);

// primitives (world space)
void addBox(MeshData& m, vec3 center, vec3 half, const mat3& rot, float mat, float ao = 1.0f);
void addBeam(MeshData& m, vec3 a, vec3 b, float w, float h, float mat);
void addCylinder(MeshData& m, vec3 a, vec3 b, float r, int sides, float mat, bool caps = true);
void addTube(MeshData& m, const std::vector<vec3>& pts, const std::vector<float>& radii, int sides, float mat,
             float ao, float flex, float seed);

// textures
std::vector<uint8_t> genFoliageTextures(int size, int layers, int& mips);  // RGBA8 sRGB, mip-major
std::vector<uint8_t> genNoiseTexture(int size, int& mips);                  // RGBA8 unorm, mip-major

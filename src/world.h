#pragma once
#include "common.h"
#include "meshgen.h"
#include "noise.h"

struct RiverSample {
    vec2 p;
    vec2 dir;
    float level;
    float halfW;
    float canyon;
    float speed;
};

struct Placement {
    vec3 pos;
    float scale;
    float yaw;
    float tint;
    float seed;
    int variant;
};

enum TreeVariant { TV_BROAD_A, TV_BROAD_B, TV_BIRCH, TV_SPRUCE_A, TV_SPRUCE_B, TV_BUSH, TV_COUNT };
static const int ROCK_VARIANTS = 4;

struct World {
    static const int HRES = 4096;  // heightmap resolution
    static const int SRES = 2048;  // splat resolution
    float size = 8192.0f;
    float cell = 2.0f;

    std::vector<float> h;      // heights (HRES^2)
    std::vector<float> wdist;  // signed distance to water edge (HRES^2)
    std::vector<float> carve;  // canyon rock factor from carving (HRES^2, freed after generation)
    std::vector<uint8_t> splat;  // RGBA (SRES^2): R water dist, G bare/path, B forest, A flowers
    float hMin = 0, hMax = 1;

    std::vector<RiverSample> river;
    vec2 lakeC{0};
    float lakeR = 230.0f;
    float lakeLevel = 0.0f;
    float valleyLevel = 0.0f;

    std::vector<Placement> trees;
    std::vector<Placement> rocks;
    MeshData structures;
    MeshData water;

    vec3 spawnPos{0};
    float spawnYaw = 0, spawnPitch = 0;

    void generate(uint32_t seed);

    float height(float x, float z) const { return sample(h, x, z); }
    float waterDist(float x, float z) const { return sample(wdist, x, z); }
    vec3 normal(float x, float z) const;
    float texelX(int i) const { return -size * 0.5f + (i + 0.5f) * cell; }

    // helpers used by structure generation
    void flatten(vec2 c, float radius, float blend, float target);
    void paintBare(vec2 c, float radius);
    int nearestRiverSample(vec2 p) const;
    float riverSide(vec2 p) const;  // sign of side relative to river flow

private:
    Perlin pn;
    std::vector<vec2> plateauLine, meadowLine;
    std::vector<vec3> exclusions;  // x, z, radius
    std::vector<std::vector<vec2>> paths;
    std::vector<vec2> bareDiscsC;
    std::vector<float> bareDiscsR;

    float sample(const std::vector<float>& a, float x, float z) const;
    float baseHeight(float x, float z) const;
    void buildRiver(const std::vector<vec2>& ctrl);
    void carveRiver();
    void carveLake();
    void placeStructures();
    std::vector<vec2> makePath(vec2 a, vec2 b, float side, uint32_t seed);
    void computeSplat();
    float forestDensity(float x, float z) const;
    bool excluded(vec2 p, float extra) const;
    void placeVegetation();
    void buildWaterMesh();
};

// structure builders (structures.cpp)
void buildCabin(MeshData& m, vec3 base, float yaw, float W, float D, float wallH, uint32_t seed);
void buildFootBridge(MeshData& m, vec3 a, vec3 b, float width);
void buildSuspensionBridge(MeshData& m, vec3 a, vec3 b, float width);
std::vector<vec3> buildPylon(MeshData& m, vec3 base, float yaw, float height);
void buildCable(MeshData& m, vec3 a, vec3 b, float sag, float radius);
void buildRuinTower(MeshData& m, const World& w, vec3 base, float radius, float maxH, uint32_t seed);
void buildFence(MeshData& m, const World& w, const std::vector<vec2>& pts, float spacing);
void buildPier(MeshData& m, vec3 shore, vec2 dir, float length, float deckY);
void buildWoodpile(MeshData& m, vec3 base, float yaw);

#pragma once
#include "vk_core.h"
#include "world.h"
#include <array>
#include <string>

struct Settings {
    int width = 1600, height = 900;
    int msaa = 2;
    int shadowRes = 2048;
    bool vsync = true;
    bool validation = false;
    float grassDensity = 1.0f;
    float grassDistance = 70.0f;
    float treeDistance = 3000.0f;
    std::string shaderDir;
};

struct Camera {
    vec3 pos{0};
    float yaw = 0, pitch = 0;
    float fov = 1.1f;  // vertical, radians
    vec3 forward() const { return vec3(std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)); }
};

// All look parameters of a scene preset (interpolated between presets)
struct Atmosphere {
    float sunElev, sunAzim;
    vec3 sunColor;
    vec3 zenith, horizon, ground;
    vec3 ambient;
    float ambientI;
    vec3 fog1Col;
    float fog1Dens, fog1Fall, fog1Base;
    float mieG, sunInscatter;
    vec3 fog2Col;
    float fog2Dens, fog2Fall, fog2Base;
    float cloudCover, cloudSoft, cloudSpeed;
    float wind;
    float exposure, saturation, contrast, vignette;
    vec3 tint;
    float volumetric;
    float windowGlow;
    float grassHeight;
};
Atmosphere lerp(const Atmosphere& a, const Atmosphere& b, float t);

struct MeshRef {
    uint32_t firstIndex = 0, indexCount = 0;
    int32_t vertexOffset = 0;
};
struct GpuInstance {
    vec4 posScale;
    vec4 rot;
};
struct TerrainInst {
    vec4 node;
    vec4 morph;
};

struct FrameUBO {
    mat4 viewProj, view, invViewProj;
    mat4 shadowMat[3];
    vec4 cascadeSplits, camPos, camFwd, sunDir, sunColor, skyZenith, skyHorizon, groundColor, ambient;
    vec4 fog1, fog1P, fog2, fog2P, wind, world, screen, clouds, grade, gradeTint, params, cascadeRadius;
};

struct FrameStats {
    uint32_t terrainNodes = 0, trees[4] = {0, 0, 0, 0}, rocks = 0, grassTiles = 0, grassBlades = 0, shadowInst = 0;
};

class Renderer {
public:
    void init(VkCore* vk, World* world, const Settings& s);
    void resize();
    // returns false if the swapchain needs to be recreated
    bool drawFrame(const Camera& cam, const Atmosphere& atm, float time, const char* screenshotPath);
    void shutdown();
    FrameStats stats;
    bool volumetricEnabled = true;
    bool grassEnabled = true;

private:
    static const int FRAMES = 2;
    static const int NTYPES = TV_COUNT + ROCK_VARIANTS;
    VkCore* vk = nullptr;
    World* world = nullptr;
    Settings set;
    VkSampleCountFlagBits msaa = VK_SAMPLE_COUNT_1_BIT;

    VkSampler sLinearClamp{}, sLinearRepeat{}, sShadow{}, sNearest{};
    Image heightTex, splatTex, noiseTex, foliageTex, shadowMap;
    Image msColor, msDepth, hdr, depthR, hdrCopy, depthCopy;
    const VkFormat HDR_FMT = VK_FORMAT_R16G16B16A16_SFLOAT;
    const VkFormat DEPTH_FMT = VK_FORMAT_D32_SFLOAT;

    Buffer meshVB, meshIB, terrainVB, terrainIB;
    MeshRef terrainSub[5];
    MeshRef typeMesh[NTYPES][4], typeLeaves[NTYPES][4];
    float typeRadius[NTYPES]{}, typeCenterY[NTYPES]{};
    MeshRef structMesh, waterMesh;

    struct ObjRec {
        vec4 posScale;
        vec4 rot;
        int type;
        float radius;
    };
    struct Tile {
        std::vector<ObjRec> objs;
        vec3 mn{1e9f}, mx{-1e9f};
    };
    static const int TILE_N = 32;
    std::vector<Tile> tiles;
    std::vector<vec2> terrainMinMax[8];  // per level

    VkDescriptorSetLayout dsl{};
    VkDescriptorPool dpool{};
    VkPipelineLayout playout{};
    VkPipeline pTerrain{}, pTerrainShadow{}, pMesh{}, pMeshShadow{}, pFoliage{}, pFoliageShadow{}, pGrass{}, pSky{}, pWater{}, pPost{};

    struct FrameData {
        VkCommandPool pool{};
        VkCommandBuffer cmd{};
        VkFence fence{};
        VkSemaphore imageAvail{};
        Buffer ubo, inst, terrainInst;
        VkDescriptorSet set{};
    };
    FrameData frames[FRAMES];
    std::vector<VkSemaphore> renderDone;
    uint32_t frameIdx = 0;
    uint64_t frameCounter = 0;
    Buffer readback;
    static const uint32_t MAX_INST = 700000;
    static const uint32_t MAX_TERRAIN_INST = 8192;

    // per-frame scratch
    std::vector<GpuInstance> mainList[NTYPES][4];
    std::vector<GpuInstance> shadowList[3][NTYPES][4];
    std::vector<TerrainInst> terrMain[5], terrShadow[5];
    struct GrassTile { float x0, z0, count, widthScale; };
    std::vector<GrassTile> grassTiles;

    void createSamplers();
    void createTextures();
    void createMeshes();
    void createTerrain();
    void buildTiles();
    void createDescriptors();
    void createPipelines();
    void createTargets();
    void destroyTargets();
    void updateDescriptors();

    struct PipeDesc;
    VkPipeline makePipeline(const PipeDesc& d);

    void fillUBO(FrameUBO& u, const Camera& cam, const Atmosphere& atm, float time);
    void selectTerrain(const vec3& cam, const vec4* planes, float maxDist, std::vector<TerrainInst> out[5]);
    void cullObjects(const Camera& cam, const vec4* planes, const FrameUBO& u);
    void selectGrass(const Camera& cam, const vec4* planes);
};

#include "renderer.h"
#include <chrono>
#include <cstring>
#include <thread>

void savePNG(const char* path, int w, int h, const uint8_t* px, bool bgra);

Atmosphere lerp(const Atmosphere& a, const Atmosphere& b, float t) {
    Atmosphere r;
#define L(f) r.f = glm::mix(a.f, b.f, t)
    L(sunElev); L(sunAzim); L(sunColor); L(zenith); L(horizon); L(ground); L(ambient); L(ambientI);
    L(fog1Col); L(fog1Dens); L(fog1Fall); L(fog1Base); L(mieG); L(sunInscatter);
    L(fog2Col); L(fog2Dens); L(fog2Fall); L(fog2Base);
    L(cloudCover); L(cloudSoft); L(cloudSpeed); L(wind);
    L(exposure); L(saturation); L(contrast); L(vignette); L(tint); L(volumetric); L(windowGlow); L(grassHeight);
#undef L
    return r;
}

struct PC {
    vec4 a{0};
    vec4 b{0};
    glm::ivec4 c{-1, 0, 0, 0};
};

struct Renderer::PipeDesc {
    std::string vs, fs;
    std::vector<VkVertexInputBindingDescription> bindings;
    std::vector<VkVertexInputAttributeDescription> attrs;
    bool depthTest = true, depthWrite = true;
    VkCompareOp cmp = VK_COMPARE_OP_GREATER_OR_EQUAL;
    std::vector<VkFormat> colors;
    VkFormat depth = VK_FORMAT_UNDEFINED;
    VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;
    bool a2c = false, bias = false, clamp = false;
};

// ---------------------------------------------------------------------------------------------
static void extractPlanes(const mat4& m, vec4 p[5]) {
    vec4 r0(m[0][0], m[1][0], m[2][0], m[3][0]);
    vec4 r1(m[0][1], m[1][1], m[2][1], m[3][1]);
    vec4 r2(m[0][2], m[1][2], m[2][2], m[3][2]);
    vec4 r3(m[0][3], m[1][3], m[2][3], m[3][3]);
    p[0] = r3 + r0; p[1] = r3 - r0; p[2] = r3 + r1; p[3] = r3 - r1; p[4] = r3 - r2;
    for (int i = 0; i < 5; ++i) p[i] /= glm::length(vec3(p[i]));
}
static bool boxVisible(const vec4* p, vec3 mn, vec3 mx) {
    for (int i = 0; i < 5; ++i) {
        vec3 n(p[i]);
        vec3 pv(n.x > 0 ? mx.x : mn.x, n.y > 0 ? mx.y : mn.y, n.z > 0 ? mx.z : mn.z);
        if (glm::dot(n, pv) + p[i].w < 0) return false;
    }
    return true;
}
static bool sphereVisible(const vec4* p, vec3 c, float r) {
    for (int i = 0; i < 5; ++i)
        if (glm::dot(vec3(p[i]), c) + p[i].w < -r) return false;
    return true;
}
static bool sphereBox(vec3 c, float r, vec3 mn, vec3 mx) {
    vec3 q = glm::clamp(c, mn, mx);
    vec3 d = q - c;
    return glm::dot(d, d) <= r * r;
}

// ---------------------------------------------------------------------------------------------
void Renderer::init(VkCore* v, World* w, const Settings& s) {
    vk = v;
    world = w;
    set = s;
    VkSampleCountFlags sup = vk->props.limits.framebufferColorSampleCounts & vk->props.limits.framebufferDepthSampleCounts;
    msaa = VK_SAMPLE_COUNT_1_BIT;
    if (set.msaa >= 8 && (sup & VK_SAMPLE_COUNT_8_BIT)) msaa = VK_SAMPLE_COUNT_8_BIT;
    else if (set.msaa >= 4 && (sup & VK_SAMPLE_COUNT_4_BIT)) msaa = VK_SAMPLE_COUNT_4_BIT;
    else if (set.msaa >= 2 && (sup & VK_SAMPLE_COUNT_2_BIT)) msaa = VK_SAMPLE_COUNT_2_BIT;
    std::printf("MSAA: %dx, shadow map %d\n", int(msaa), set.shadowRes);

    createSamplers();
    createTextures();
    createMeshes();
    createTerrain();
    buildTiles();
    createDescriptors();
    createPipelines();
    for (auto& f : frames) {
        VkCommandPoolCreateInfo cpi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        cpi.queueFamilyIndex = vk->qfam;
        VK_CHECK(vkCreateCommandPool(vk->device, &cpi, nullptr, &f.pool));
        VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        ai.commandPool = f.pool;
        ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        ai.commandBufferCount = 1;
        VK_CHECK(vkAllocateCommandBuffers(vk->device, &ai, &f.cmd));
        VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        VK_CHECK(vkCreateFence(vk->device, &fci, nullptr, &f.fence));
        VkSemaphoreCreateInfo sci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        VK_CHECK(vkCreateSemaphore(vk->device, &sci, nullptr, &f.imageAvail));
        f.inst = vk->createBuffer(sizeof(GpuInstance) * MAX_INST, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, true);
        f.terrainInst = vk->createBuffer(sizeof(TerrainInst) * MAX_TERRAIN_INST, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, true);
    }
    createTargets();
}

void Renderer::createSamplers() {
    VkSamplerCreateInfo ci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    ci.magFilter = VK_FILTER_LINEAR;
    ci.minFilter = VK_FILTER_LINEAR;
    ci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    ci.addressModeU = ci.addressModeV = ci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    ci.maxLod = VK_LOD_CLAMP_NONE;
    VK_CHECK(vkCreateSampler(vk->device, &ci, nullptr, &sLinearClamp));
    ci.addressModeU = ci.addressModeV = ci.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    if (vk->hasAniso) {
        ci.anisotropyEnable = VK_TRUE;
        ci.maxAnisotropy = std::min(8.0f, vk->props.limits.maxSamplerAnisotropy);
    }
    VK_CHECK(vkCreateSampler(vk->device, &ci, nullptr, &sLinearRepeat));
    VkSamplerCreateInfo sc{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sc.magFilter = sc.minFilter = VK_FILTER_LINEAR;
    sc.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    sc.addressModeU = sc.addressModeV = sc.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    sc.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
    sc.compareEnable = VK_TRUE;
    sc.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    VK_CHECK(vkCreateSampler(vk->device, &sc, nullptr, &sShadow));
    VkSamplerCreateInfo nc{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    nc.magFilter = nc.minFilter = VK_FILTER_NEAREST;
    nc.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    nc.addressModeU = nc.addressModeV = nc.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    VK_CHECK(vkCreateSampler(vk->device, &nc, nullptr, &sNearest));
}

void Renderer::createTextures() {
    const int HR = World::HRES;
    std::vector<uint16_t> hd(size_t(HR) * HR);
    float range = world->hMax - world->hMin;
    for (size_t i = 0; i < hd.size(); ++i)
        hd[i] = uint16_t(glm::clamp((world->h[i] - world->hMin) / range, 0.0f, 1.0f) * 65535.0f + 0.5f);
    heightTex = vk->createImage(HR, HR, 1, 1, VK_FORMAT_R16_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    vk->uploadImage(heightTex, hd.data(), hd.size() * 2, 2);

    const int SR = World::SRES;
    splatTex = vk->createImage(SR, SR, 1, 1, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    vk->uploadImage(splatTex, world->splat.data(), world->splat.size(), 4);

    int mips = 0;
    auto nd = genNoiseTexture(512, mips);
    noiseTex = vk->createImage(512, 512, 1, mips, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    vk->uploadImage(noiseTex, nd.data(), nd.size(), 4);

    auto fd = genFoliageTextures(512, FOLIAGE_LAYERS, mips);
    foliageTex = vk->createImage(512, 512, FOLIAGE_LAYERS, mips, VK_FORMAT_R8G8B8A8_SRGB,
                                 VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_SAMPLE_COUNT_1_BIT, true);
    vk->uploadImage(foliageTex, fd.data(), fd.size(), 4);

    shadowMap = vk->createImage(set.shadowRes, set.shadowRes, 3, 1, DEPTH_FMT,
                                VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_SAMPLE_COUNT_1_BIT, true, true);
}

void Renderer::createMeshes() {
    MeshData all;
    auto add = [&](const MeshData& m) {
        MeshRef r;
        r.firstIndex = uint32_t(all.i.size());
        r.indexCount = uint32_t(m.i.size());
        r.vertexOffset = int32_t(all.v.size());
        all.v.insert(all.v.end(), m.v.begin(), m.v.end());
        all.i.insert(all.i.end(), m.i.begin(), m.i.end());
        return r;
    };
    TreeModel models[TV_COUNT];
    {
        std::vector<std::thread> th;
        th.emplace_back([&] { models[TV_BROAD_A] = genBroadleaf(11, LEAF_BROAD, 1.0f); });
        th.emplace_back([&] { models[TV_BROAD_B] = genBroadleaf(23, LEAF_BROAD, 1.15f); });
        th.emplace_back([&] { models[TV_BIRCH] = genBroadleaf(37, LEAF_SMALL, 0.9f); });
        th.emplace_back([&] { models[TV_SPRUCE_A] = genConifer(51); });
        th.emplace_back([&] { models[TV_SPRUCE_B] = genConifer(67); });
        th.emplace_back([&] { models[TV_BUSH] = genBush(83, LEAF_BROAD); });
        for (auto& t : th) t.join();
    }
    for (int v = 0; v < TV_COUNT; ++v) {
        for (int l = 0; l < 4; ++l) {
            typeMesh[v][l] = add(models[v].bark[l]);
            typeLeaves[v][l] = add(models[v].leaves[l]);
        }
        typeRadius[v] = models[v].radius;
        typeCenterY[v] = models[v].height * 0.5f;
        std::printf("  tree %d: LOD tris %u/%u/%u/%u\n", v, (typeMesh[v][0].indexCount + typeLeaves[v][0].indexCount) / 3,
                    (typeMesh[v][1].indexCount + typeLeaves[v][1].indexCount) / 3,
                    (typeMesh[v][2].indexCount + typeLeaves[v][2].indexCount) / 3,
                    (typeMesh[v][3].indexCount + typeLeaves[v][3].indexCount) / 3);
    }
    for (int r = 0; r < ROCK_VARIANTS; ++r) {
        int t = TV_COUNT + r;
        typeMesh[t][0] = add(genRock(100 + r, 3));
        typeMesh[t][1] = add(genRock(100 + r, 1));
        typeMesh[t][2] = typeMesh[t][3] = typeMesh[t][1];
        typeRadius[t] = 1.3f;
        typeCenterY[t] = 0.0f;
    }
    structMesh = add(world->structures);
    waterMesh = add(world->water);
    meshVB = vk->createDeviceBuffer(all.v.data(), all.v.size() * sizeof(Vertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    meshIB = vk->createDeviceBuffer(all.i.data(), all.i.size() * 4, VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
    std::printf("  mesh library: %zu vertices, %zu triangles\n", all.v.size(), all.i.size() / 3);
}

void Renderer::createTerrain() {
    const int N = 32;
    std::vector<vec2> gv;
    for (int z = 0; z <= N; ++z)
        for (int x = 0; x <= N; ++x) gv.push_back(vec2(float(x) / N, float(z) / N));
    std::vector<uint32_t> gi;
    auto addCells = [&](int x0, int z0, int x1, int z1) {
        for (int z = z0; z < z1; ++z)
            for (int x = x0; x < x1; ++x) {
                uint32_t a = z * (N + 1) + x, b = a + 1, c = a + N + 1, d = c + 1;
                uint32_t q[6] = {a, c, b, b, c, d};
                gi.insert(gi.end(), q, q + 6);
            }
    };
    terrainSub[0].firstIndex = 0;
    addCells(0, 0, N, N);
    terrainSub[0].indexCount = uint32_t(gi.size());
    for (int q = 0; q < 4; ++q) {
        int qx = q & 1, qz = q >> 1;
        terrainSub[1 + q].firstIndex = uint32_t(gi.size());
        addCells(qx * N / 2, qz * N / 2, qx * N / 2 + N / 2, qz * N / 2 + N / 2);
        terrainSub[1 + q].indexCount = uint32_t(gi.size()) - terrainSub[1 + q].firstIndex;
    }
    terrainVB = vk->createDeviceBuffer(gv.data(), gv.size() * sizeof(vec2), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    terrainIB = vk->createDeviceBuffer(gi.data(), gi.size() * 4, VK_BUFFER_USAGE_INDEX_BUFFER_BIT);

    // min/max pyramid; level 0 nodes = 32 texels
    const int HR = World::HRES;
    int n0 = HR / 32;
    terrainMinMax[0].resize(size_t(n0) * n0);
    for (int nz = 0; nz < n0; ++nz)
        for (int nx = 0; nx < n0; ++nx) {
            float mn = 1e9f, mx = -1e9f;
            for (int z = std::max(0, nz * 32 - 1); z <= std::min(HR - 1, nz * 32 + 32); ++z)
                for (int x = std::max(0, nx * 32 - 1); x <= std::min(HR - 1, nx * 32 + 32); ++x) {
                    float h = world->h[size_t(z) * HR + x];
                    mn = std::min(mn, h);
                    mx = std::max(mx, h);
                }
            terrainMinMax[0][nz * n0 + nx] = vec2(mn, mx);
        }
    for (int l = 1; l < 8; ++l) {
        int n = n0 >> l, pn = n0 >> (l - 1);
        terrainMinMax[l].resize(size_t(n) * n);
        for (int z = 0; z < n; ++z)
            for (int x = 0; x < n; ++x) {
                vec2 a = terrainMinMax[l - 1][(2 * z) * pn + 2 * x], b = terrainMinMax[l - 1][(2 * z) * pn + 2 * x + 1];
                vec2 c = terrainMinMax[l - 1][(2 * z + 1) * pn + 2 * x], d = terrainMinMax[l - 1][(2 * z + 1) * pn + 2 * x + 1];
                terrainMinMax[l][z * n + x] = vec2(std::min(std::min(a.x, b.x), std::min(c.x, d.x)), std::max(std::max(a.y, b.y), std::max(c.y, d.y)));
            }
    }
}

void Renderer::buildTiles() {
    tiles.assign(TILE_N * TILE_N, Tile{});
    float ts = world->size / TILE_N;
    auto addObj = [&](const Placement& p, int type) {
        int tx = glm::clamp(int((p.pos.x + world->size * 0.5f) / ts), 0, TILE_N - 1);
        int tz = glm::clamp(int((p.pos.z + world->size * 0.5f) / ts), 0, TILE_N - 1);
        Tile& t = tiles[tz * TILE_N + tx];
        ObjRec o;
        o.posScale = vec4(p.pos, p.scale);
        o.rot = vec4(std::cos(p.yaw), std::sin(p.yaw), p.tint, p.seed);
        o.type = type;
        o.radius = typeRadius[type] * p.scale;
        t.objs.push_back(o);
        float top = p.pos.y + 2.0f * typeCenterY[type] * p.scale + o.radius;
        t.mn = glm::min(t.mn, p.pos - vec3(o.radius, o.radius, o.radius));
        t.mx = glm::max(t.mx, vec3(p.pos.x + o.radius, top, p.pos.z + o.radius));
    };
    for (auto& p : world->trees) addObj(p, p.variant);
    for (auto& p : world->rocks) addObj(p, TV_COUNT + p.variant);
}

void Renderer::createDescriptors() {
    std::vector<VkDescriptorSetLayoutBinding> b(10);
    for (uint32_t i = 0; i < 10; ++i) {
        b[i].binding = i;
        b[i].descriptorCount = 1;
        b[i].descriptorType = i == 0 ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        b[i].stageFlags = VK_SHADER_STAGE_ALL_GRAPHICS;
    }
    VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    lci.bindingCount = uint32_t(b.size());
    lci.pBindings = b.data();
    VK_CHECK(vkCreateDescriptorSetLayout(vk->device, &lci, nullptr, &dsl));
    VkDescriptorPoolSize ps[2] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, FRAMES}, {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 9 * FRAMES}};
    VkDescriptorPoolCreateInfo pci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pci.maxSets = FRAMES;
    pci.poolSizeCount = 2;
    pci.pPoolSizes = ps;
    VK_CHECK(vkCreateDescriptorPool(vk->device, &pci, nullptr, &dpool));
    for (auto& f : frames) {
        VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        ai.descriptorPool = dpool;
        ai.descriptorSetCount = 1;
        ai.pSetLayouts = &dsl;
        VK_CHECK(vkAllocateDescriptorSets(vk->device, &ai, &f.set));
        f.ubo = vk->createBuffer(sizeof(FrameUBO), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
        VkDescriptorBufferInfo bi{f.ubo.buf, 0, sizeof(FrameUBO)};
        VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        w.dstSet = f.set;
        w.dstBinding = 0;
        w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        w.pBufferInfo = &bi;
        vkUpdateDescriptorSets(vk->device, 1, &w, 0, nullptr);
    }
    VkPushConstantRange pr{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(PC)};
    VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    plci.setLayoutCount = 1;
    plci.pSetLayouts = &dsl;
    plci.pushConstantRangeCount = 1;
    plci.pPushConstantRanges = &pr;
    VK_CHECK(vkCreatePipelineLayout(vk->device, &plci, nullptr, &playout));
}

void Renderer::updateDescriptors() {
    struct Img { uint32_t binding; VkImageView view; VkSampler s; };
    Img imgs[] = {{1, heightTex.view, sLinearClamp}, {2, splatTex.view, sLinearClamp}, {3, noiseTex.view, sLinearRepeat},
                  {4, shadowMap.view, sShadow},       {5, foliageTex.view, sLinearRepeat}, {6, hdrCopy.view, sLinearClamp},
                  {7, depthCopy.view, sNearest},      {8, hdr.view, sNearest},           {9, depthR.view, sNearest}};
    for (auto& f : frames) {
        std::vector<VkDescriptorImageInfo> infos;
        std::vector<VkWriteDescriptorSet> ws;
        infos.reserve(9);
        for (auto& im : imgs) {
            infos.push_back({im.s, im.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL});
            VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            w.dstSet = f.set;
            w.dstBinding = im.binding;
            w.descriptorCount = 1;
            w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            w.pImageInfo = &infos.back();
            ws.push_back(w);
        }
        vkUpdateDescriptorSets(vk->device, uint32_t(ws.size()), ws.data(), 0, nullptr);
    }
}

VkPipeline Renderer::makePipeline(const PipeDesc& d) {
    std::vector<VkPipelineShaderStageCreateInfo> stages;
    VkShaderModule vsm = vk->loadShader(set.shaderDir + "/" + d.vs + ".spv");
    VkShaderModule fsm = VK_NULL_HANDLE;
    VkPipelineShaderStageCreateInfo s{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
    s.stage = VK_SHADER_STAGE_VERTEX_BIT;
    s.module = vsm;
    s.pName = "main";
    stages.push_back(s);
    if (!d.fs.empty()) {
        fsm = vk->loadShader(set.shaderDir + "/" + d.fs + ".spv");
        s.stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        s.module = fsm;
        stages.push_back(s);
    }
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vi.vertexBindingDescriptionCount = uint32_t(d.bindings.size());
    vi.pVertexBindingDescriptions = d.bindings.data();
    vi.vertexAttributeDescriptionCount = uint32_t(d.attrs.size());
    vi.pVertexAttributeDescriptions = d.attrs.data();
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount = 1;
    vp.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode = VK_CULL_MODE_NONE;
    rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rs.depthBiasEnable = d.bias;
    rs.depthClampEnable = d.clamp && vk->hasDepthClamp;
    rs.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = d.samples;
    ms.alphaToCoverageEnable = d.a2c;
    VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    ds.depthTestEnable = d.depthTest;
    ds.depthWriteEnable = d.depthWrite;
    ds.depthCompareOp = d.cmp;
    std::vector<VkPipelineColorBlendAttachmentState> cbs(d.colors.size());
    for (auto& c : cbs) c.colorWriteMask = 0xF;
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = uint32_t(cbs.size());
    cb.pAttachments = cbs.data();
    std::vector<VkDynamicState> dyn = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    if (d.bias) dyn.push_back(VK_DYNAMIC_STATE_DEPTH_BIAS);
    VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dy.dynamicStateCount = uint32_t(dyn.size());
    dy.pDynamicStates = dyn.data();
    VkPipelineRenderingCreateInfo rci{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    rci.colorAttachmentCount = uint32_t(d.colors.size());
    rci.pColorAttachmentFormats = d.colors.data();
    rci.depthAttachmentFormat = d.depth;
    VkGraphicsPipelineCreateInfo pci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    pci.pNext = &rci;
    pci.stageCount = uint32_t(stages.size());
    pci.pStages = stages.data();
    pci.pVertexInputState = &vi;
    pci.pInputAssemblyState = &ia;
    pci.pViewportState = &vp;
    pci.pRasterizationState = &rs;
    pci.pMultisampleState = &ms;
    pci.pDepthStencilState = &ds;
    pci.pColorBlendState = &cb;
    pci.pDynamicState = &dy;
    pci.layout = playout;
    VkPipeline p;
    VK_CHECK(vkCreateGraphicsPipelines(vk->device, VK_NULL_HANDLE, 1, &pci, nullptr, &p));
    vkDestroyShaderModule(vk->device, vsm, nullptr);
    if (fsm) vkDestroyShaderModule(vk->device, fsm, nullptr);
    return p;
}

void Renderer::createPipelines() {
    std::vector<VkVertexInputBindingDescription> meshB = {{0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX},
                                                          {1, sizeof(GpuInstance), VK_VERTEX_INPUT_RATE_INSTANCE}};
    std::vector<VkVertexInputAttributeDescription> meshA = {
        {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, pos)},   {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, nrm)},
        {2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Vertex, uv)},       {3, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Vertex, data)},
        {4, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 0},                     {5, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 16}};
    std::vector<VkVertexInputBindingDescription> terrB = {{0, sizeof(vec2), VK_VERTEX_INPUT_RATE_VERTEX},
                                                          {1, sizeof(TerrainInst), VK_VERTEX_INPUT_RATE_INSTANCE}};
    std::vector<VkVertexInputAttributeDescription> terrA = {{0, 0, VK_FORMAT_R32G32_SFLOAT, 0},
                                                            {1, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 0},
                                                            {2, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 16}};
    std::vector<VkVertexInputBindingDescription> waterB = {{0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX}};
    std::vector<VkVertexInputAttributeDescription> waterA(meshA.begin(), meshA.begin() + 4);

    PipeDesc d;
    d.colors = {HDR_FMT};
    d.depth = DEPTH_FMT;
    d.samples = msaa;

    PipeDesc t = d;
    t.vs = "terrain.vert"; t.fs = "terrain.frag"; t.bindings = terrB; t.attrs = terrA;
    pTerrain = makePipeline(t);
    PipeDesc m = d;
    m.vs = "mesh.vert"; m.fs = "mesh.frag"; m.bindings = meshB; m.attrs = meshA;
    pMesh = makePipeline(m);
    PipeDesc f = m;
    f.fs = "foliage.frag";
    f.a2c = msaa != VK_SAMPLE_COUNT_1_BIT;
    pFoliage = makePipeline(f);
    PipeDesc g = d;
    g.vs = "grass.vert"; g.fs = "grass.frag";
    pGrass = makePipeline(g);
    PipeDesc sk = d;
    sk.vs = "fullscreen.vert"; sk.fs = "sky.frag"; sk.depthWrite = false;
    pSky = makePipeline(sk);

    PipeDesc sh;
    sh.depth = DEPTH_FMT;
    sh.cmp = VK_COMPARE_OP_LESS_OR_EQUAL;
    sh.bias = true;
    sh.clamp = true;
    PipeDesc ts = sh;
    ts.vs = "terrain.vert"; ts.bindings = terrB; ts.attrs = terrA;
    pTerrainShadow = makePipeline(ts);
    PipeDesc ms = sh;
    ms.vs = "mesh.vert"; ms.bindings = meshB; ms.attrs = meshA;
    pMeshShadow = makePipeline(ms);
    PipeDesc fs = ms;
    fs.fs = "foliage_shadow.frag";
    pFoliageShadow = makePipeline(fs);

    PipeDesc w;
    w.vs = "water.vert"; w.fs = "water.frag"; w.bindings = waterB; w.attrs = waterA;
    w.colors = {HDR_FMT};
    w.depth = DEPTH_FMT;
    pWater = makePipeline(w);

    PipeDesc p;
    p.vs = "fullscreen.vert"; p.fs = "post.frag";
    p.colors = {vk->swapFormat};
    p.depthTest = p.depthWrite = false;
    pPost = makePipeline(p);
}

void Renderer::createTargets() {
    uint32_t w = vk->swapExtent.width, h = vk->swapExtent.height;
    if (msaa != VK_SAMPLE_COUNT_1_BIT) {
        msColor = vk->createImage(w, h, 1, 1, HDR_FMT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT, msaa);
        msDepth = vk->createImage(w, h, 1, 1, DEPTH_FMT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT, msaa);
    }
    hdr = vk->createImage(w, h, 1, 1, HDR_FMT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    depthR = vk->createImage(w, h, 1, 1, DEPTH_FMT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    hdrCopy = vk->createImage(w, h, 1, 1, HDR_FMT, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    depthCopy = vk->createImage(w, h, 1, 1, DEPTH_FMT, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    {
        VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bci.size = VkDeviceSize(w) * h * 4;
        bci.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        VmaAllocationCreateInfo aci{};
        aci.usage = VMA_MEMORY_USAGE_AUTO;
        aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
        VmaAllocationInfo info{};
        VK_CHECK(vmaCreateBuffer(vk->vma, &bci, &aci, &readback.buf, &readback.alloc, &info));
        readback.mapped = info.pMappedData;
        readback.size = bci.size;
    }
    renderDone.resize(vk->swapImages.size());
    for (auto& s : renderDone) {
        VkSemaphoreCreateInfo sci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        VK_CHECK(vkCreateSemaphore(vk->device, &sci, nullptr, &s));
    }
    updateDescriptors();
}

void Renderer::destroyTargets() {
    vk->destroyImage(msColor);
    vk->destroyImage(msDepth);
    vk->destroyImage(hdr);
    vk->destroyImage(depthR);
    vk->destroyImage(hdrCopy);
    vk->destroyImage(depthCopy);
    vk->destroyBuffer(readback);
    for (auto s : renderDone) vkDestroySemaphore(vk->device, s, nullptr);
    renderDone.clear();
}

void Renderer::resize() {
    destroyTargets();
    createTargets();
}

// ---------------------------------------------------------------------------------------------
void Renderer::fillUBO(FrameUBO& u, const Camera& cam, const Atmosphere& atm, float time) {
    float W = float(vk->swapExtent.width), H = float(vk->swapExtent.height);
    float aspect = W / H;
    vec3 f = cam.forward();
    mat4 view = glm::lookAt(cam.pos, cam.pos + f, vec3(0, 1, 0));
    const float nearZ = 0.1f;
    float fy = 1.0f / std::tan(cam.fov * 0.5f);
    mat4 proj(0.0f);
    proj[0][0] = fy / aspect;
    proj[1][1] = -fy;
    proj[2][3] = -1.0f;
    proj[3][2] = nearZ;
    u.view = view;
    u.viewProj = proj * view;
    u.invViewProj = glm::inverse(u.viewProj);

    float e = glm::radians(atm.sunElev), az = glm::radians(atm.sunAzim);
    vec3 sun = glm::normalize(vec3(std::cos(e) * std::sin(az), std::sin(e), -std::cos(e) * std::cos(az)));

    // cascades
    const float splits[4] = {nearZ, 16.0f, 55.0f, 200.0f};
    vec3 right = glm::normalize(glm::cross(f, vec3(0, 1, 0)));
    vec3 up = glm::cross(right, f);
    float th = std::tan(cam.fov * 0.5f), tw = th * aspect;
    for (int c = 0; c < 3; ++c) {
        vec3 corners[8];
        int k = 0;
        for (int e2 = 0; e2 < 2; ++e2) {
            float d = splits[c + e2];
            for (int sy = -1; sy <= 1; sy += 2)
                for (int sx = -1; sx <= 1; sx += 2) corners[k++] = cam.pos + f * d + right * (sx * tw * d) + up * (sy * th * d);
        }
        vec3 center(0);
        for (auto& p : corners) center += p;
        center /= 8.0f;
        float radius = 0;
        for (auto& p : corners) radius = std::max(radius, glm::length(p - center));
        radius = std::ceil(radius * 4.0f) / 4.0f;
        const float back = 700.0f;
        vec3 upRef = std::abs(sun.y) > 0.99f ? vec3(0, 0, 1) : vec3(0, 1, 0);
        mat4 lv = glm::lookAt(center + sun * (radius + back), center, upRef);
        mat4 lp = glm::ortho(-radius, radius, -radius, radius, 0.0f, 2.0f * radius + back);
        mat4 m = lp * lv;
        vec4 o = m * vec4(0, 0, 0, 1);
        float hr = set.shadowRes * 0.5f;
        vec2 oo = vec2(o) * hr;
        vec2 off = (glm::round(oo) - oo) / hr;
        lp[3][0] += off.x;
        lp[3][1] += off.y;
        u.shadowMat[c] = lp * lv;
        u.cascadeRadius[c] = radius;
    }
    u.cascadeRadius.w = 0;
    u.cascadeSplits = vec4(splits[1], splits[2], splits[3], 1.0f / set.shadowRes);
    u.camPos = vec4(cam.pos, time);
    u.camFwd = vec4(f, 0);
    u.sunDir = vec4(sun, 0);
    u.sunColor = vec4(atm.sunColor, 0);
    u.skyZenith = vec4(atm.zenith, 0);
    u.skyHorizon = vec4(atm.horizon, 0);
    u.groundColor = vec4(atm.ground, 0);
    u.ambient = vec4(atm.ambient, atm.ambientI);
    u.fog1 = vec4(atm.fog1Col, atm.fog1Dens);
    u.fog1P = vec4(atm.fog1Fall, atm.fog1Base, atm.mieG, atm.sunInscatter);
    u.fog2 = vec4(atm.fog2Col, atm.fog2Dens);
    u.fog2P = vec4(atm.fog2Fall, atm.fog2Base, atm.volumetric, volumetricEnabled ? 1.0f : 0.0f);
    vec2 wd = glm::normalize(vec2(1.0f, 0.35f));
    u.wind = vec4(wd.x, wd.y, atm.wind, 0);
    u.world = vec4(world->size, world->hMin, world->hMax - world->hMin, float(World::HRES));
    u.screen = vec4(W, H, 1.0f / W, 1.0f / H);
    u.clouds = vec4(atm.cloudCover, atm.cloudSoft, atm.cloudSpeed, 2200.0f);
    u.grade = vec4(atm.exposure, atm.saturation, atm.contrast, atm.vignette);
    u.gradeTint = vec4(atm.tint, float(frameCounter % 64));
    u.params = vec4(nearZ, set.grassDistance, float(msaa), atm.windowGlow);
}

void Renderer::selectTerrain(const vec3& cam, const vec4* planes, float maxDist, std::vector<TerrainInst> out[5]) {
    for (int i = 0; i < 5; ++i) out[i].clear();
    float ranges[8];
    for (int l = 0; l < 8; ++l) ranges[l] = 150.0f * float(1 << l);
    const float half = world->size * 0.5f;
    auto add = [&](int type, float x0, float z0, float size, int lvl) {
        float prev = lvl > 0 ? ranges[lvl - 1] : 0.0f;
        float end = ranges[lvl] * 0.95f;
        float start = prev + (end - prev) * 0.66f;
        out[type].push_back({vec4(x0, z0, size, float(lvl)), vec4(start, end, 0, 0)});
    };
    struct Sel {
        Renderer* r;
        const vec3& cam;
        const vec4* planes;
        float maxDist;
        float* ranges;
        float half;
        decltype(add)& addf;
        bool go(int lvl, int nx, int nz) {
            float size = 64.0f * float(1 << lvl);
            float x0 = -half + nx * size, z0 = -half + nz * size;
            int n = (World::HRES / 32) >> lvl;
            vec2 mm = r->terrainMinMax[lvl][nz * n + nx];
            vec3 mn(x0, mm.x, z0), mx(x0 + size, mm.y, z0 + size);
            if (!sphereBox(cam, ranges[lvl], mn, mx)) return false;
            if (!sphereBox(cam, maxDist, mn, mx)) return true;
            if (planes && !boxVisible(planes, mn, mx)) return true;
            if (lvl == 0) { addf(0, x0, z0, size, lvl); return true; }
            if (!sphereBox(cam, ranges[lvl - 1], mn, mx)) { addf(0, x0, z0, size, lvl); return true; }
            for (int c = 0; c < 4; ++c) {
                int cx = nx * 2 + (c & 1), cz = nz * 2 + (c >> 1);
                if (!go(lvl - 1, cx, cz)) addf(1 + c, x0, z0, size, lvl);
            }
            return true;
        }
    } sel{this, cam, planes, maxDist, ranges, half, add};
    sel.go(7, 0, 0);
}

void Renderer::cullObjects(const Camera& cam, const vec4* planes, const FrameUBO& u) {
    for (int t = 0; t < NTYPES; ++t)
        for (int l = 0; l < 4; ++l) {
            mainList[t][l].clear();
            for (int c = 0; c < 3; ++c) shadowList[c][t][l].clear();
        }
    vec3 cp = cam.pos;
    float maxD = set.treeDistance;
    float shadowFar = u.cascadeSplits.z + 20.0f;
    for (const Tile& t : tiles) {
        if (t.objs.empty()) continue;
        vec3 q = glm::clamp(cp, t.mn, t.mx);
        float dt = glm::length(q - cp);
        if (dt > maxD) continue;
        bool inView = boxVisible(planes, t.mn, t.mx);
        bool shadowCand = dt < shadowFar;
        if (!inView && !shadowCand) continue;
        for (const ObjRec& o : t.objs) {
            float s = o.posScale.w;
            vec3 c = vec3(o.posScale) + vec3(0, typeCenterY[o.type] * s, 0);
            vec3 dv = c - cp;
            float d2 = glm::dot(dv, dv);
            bool isTree = o.type < TV_COUNT;
            float limit;
            if (isTree) limit = o.type == TV_BUSH ? maxD * 0.4f : maxD;
            else limit = s > 2.5f ? 1500.0f : 650.0f;
            float lr = limit + o.radius;
            if (d2 > lr * lr) continue;
            float d = std::sqrt(d2);
            // stochastic thinning of far trees; terrain shader paints the canopy colour to compensate
            if (isTree && d > 700.0f) {
                float keep = (700.0f / d) * (700.0f / d);
                if (o.type == TV_BUSH) keep = 0.0f;
                float r = hash2f(int(o.posScale.x * 8.0f), int(o.posScale.z * 8.0f), 911u);
                if (r > keep) continue;
            }
            GpuInstance gi{o.posScale, o.rot};
            if (inView && sphereVisible(planes, c, o.radius)) {
                int lod;
                if (isTree) {
                    float k = o.type == TV_BUSH ? 0.5f : 1.0f;
                    lod = d < 55.0f * k ? 0 : (d < 200.0f * k ? 1 : (d < 850.0f * k ? 2 : 3));
                } else {
                    lod = d < 60.0f * std::max(1.0f, s) ? 0 : 1;
                }
                mainList[o.type][lod].push_back(gi);
            }
            if (d < shadowFar + o.radius) {
                for (int ci = 0; ci < 3; ++ci) {
                    vec4 sp = u.shadowMat[ci] * vec4(c, 1.0f);
                    float rn = o.radius / u.cascadeRadius[ci];
                    if (std::abs(sp.x) <= 1.0f + rn && std::abs(sp.y) <= 1.0f + rn) {
                        int lod = isTree ? ci : (ci == 0 ? 0 : 1);
                        shadowList[ci][o.type][lod].push_back(gi);
                    }
                }
            }
        }
    }
}

void Renderer::selectGrass(const Camera& cam, const vec4* planes) {
    grassTiles.clear();
    if (!grassEnabled) return;
    const float T = 8.0f;
    float R = set.grassDistance;
    int i0 = int(std::floor((cam.pos.x - R) / T)), i1 = int(std::floor((cam.pos.x + R) / T));
    int j0 = int(std::floor((cam.pos.z - R) / T)), j1 = int(std::floor((cam.pos.z + R) / T));
    const float maxPerTile = 7000.0f * set.grassDensity;
    for (int j = j0; j <= j1; ++j)
        for (int i = i0; i <= i1; ++i) {
            float x0 = i * T, z0 = j * T;
            vec2 c(x0 + T * 0.5f, z0 + T * 0.5f);
            float hy = world->height(c.x, c.y);
            vec3 cc(c.x, hy, c.y);
            float d = glm::length(cc - cam.pos);
            if (d - T * 0.75f > R) continue;
            if (!boxVisible(planes, vec3(x0, hy - 8.0f, z0), vec3(x0 + T, hy + 8.0f, z0 + T))) continue;
            float dd = std::max(d - T * 0.6f, 0.0f);
            float dens = std::max(0.045f, 1.0f / (1.0f + (dd / 11.0f) * (dd / 11.0f)));
            float count = std::max(48.0f, maxPerTile * dens);
            float ws = glm::clamp(std::sqrt(maxPerTile / count) * 0.8f, 1.0f, 3.2f);
            grassTiles.push_back({x0, z0, count, ws});
        }
}

// ---------------------------------------------------------------------------------------------
bool Renderer::drawFrame(const Camera& cam, const Atmosphere& atm, float time, const char* screenshotPath) {
    FrameData& fr = frames[frameIdx];
    VK_CHECK(vkWaitForFences(vk->device, 1, &fr.fence, VK_TRUE, UINT64_MAX));
    uint32_t imgIdx = 0;
    VkResult ar = vkAcquireNextImageKHR(vk->device, vk->swapchain, UINT64_MAX, fr.imageAvail, VK_NULL_HANDLE, &imgIdx);
    if (ar == VK_ERROR_OUT_OF_DATE_KHR) return false;
    VK_CHECK(vkResetFences(vk->device, 1, &fr.fence));

    // ---- CPU side
    FrameUBO u;
    fillUBO(u, cam, atm, time);
    std::memcpy(fr.ubo.mapped, &u, sizeof(u));
    vk->flush(fr.ubo);
    vec4 planes[5];
    extractPlanes(u.viewProj, planes);
    selectTerrain(cam.pos, planes, 1e9f, terrMain);
    selectTerrain(cam.pos, nullptr, u.cascadeSplits.z + 80.0f, terrShadow);
    cullObjects(cam, planes, u);
    selectGrass(cam, planes);

    struct Range { uint32_t first = 0, count = 0; };
    Range tMain[5], tShadow[5];
    {
        TerrainInst* dst = (TerrainInst*)fr.terrainInst.mapped;
        uint32_t cur = 0;
        auto put = [&](std::vector<TerrainInst>& v) {
            Range r{cur, uint32_t(std::min<size_t>(v.size(), MAX_TERRAIN_INST - cur))};
            std::memcpy(dst + cur, v.data(), r.count * sizeof(TerrainInst));
            cur += r.count;
            return r;
        };
        for (int i = 0; i < 5; ++i) tMain[i] = put(terrMain[i]);
        for (int i = 0; i < 5; ++i) tShadow[i] = put(terrShadow[i]);
        vk->flush(fr.terrainInst);
        stats.terrainNodes = 0;
        for (int i = 0; i < 5; ++i) stats.terrainNodes += tMain[i].count;
    }
    Range oMain[NTYPES][4], oShadow[3][NTYPES][4];
    {
        GpuInstance* dst = (GpuInstance*)fr.inst.mapped;
        uint32_t cur = 0;
        dst[cur++] = GpuInstance{vec4(0, 0, 0, 1), vec4(1, 0, 0, 0)};
        auto put = [&](std::vector<GpuInstance>& v) {
            Range r{cur, uint32_t(std::min<size_t>(v.size(), MAX_INST - cur))};
            std::memcpy(dst + cur, v.data(), r.count * sizeof(GpuInstance));
            cur += r.count;
            return r;
        };
        for (int t = 0; t < NTYPES; ++t)
            for (int l = 0; l < 4; ++l) oMain[t][l] = put(mainList[t][l]);
        for (int c = 0; c < 3; ++c)
            for (int t = 0; t < NTYPES; ++t)
                for (int l = 0; l < 4; ++l) oShadow[c][t][l] = put(shadowList[c][t][l]);
        vk->flush(fr.inst);
        for (int l = 0; l < 4; ++l) {
            stats.trees[l] = 0;
            for (int t = 0; t < TV_COUNT; ++t) stats.trees[l] += oMain[t][l].count;
        }
        stats.rocks = 0;
        for (int t = TV_COUNT; t < NTYPES; ++t) stats.rocks += oMain[t][0].count + oMain[t][1].count;
        stats.shadowInst = 0;
        for (int c = 0; c < 3; ++c)
            for (int t = 0; t < NTYPES; ++t)
                for (int l = 0; l < 4; ++l) stats.shadowInst += oShadow[c][t][l].count;
        stats.grassTiles = uint32_t(grassTiles.size());
        stats.grassBlades = 0;
        for (auto& g : grassTiles) stats.grassBlades += uint32_t(g.count);
    }

    // ---- record
    VkCommandBuffer cmd = fr.cmd;
    VK_CHECK(vkResetCommandPool(vk->device, fr.pool, 0));
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cmd, &bi);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, playout, 0, 1, &fr.set, 0, nullptr);
    VkDeviceSize zero = 0;
    uint32_t W = vk->swapExtent.width, H = vk->swapExtent.height;
    auto setViewport = [&](uint32_t w, uint32_t h) {
        VkViewport vp{0, 0, float(w), float(h), 0.0f, 1.0f};
        VkRect2D sc{{0, 0}, {w, h}};
        vkCmdSetViewport(cmd, 0, 1, &vp);
        vkCmdSetScissor(cmd, 0, 1, &sc);
    };
    auto drawTerrain = [&](VkPipeline p, Range* ranges, int cascade) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, p);
        PC pcv;
        pcv.c.x = cascade;
        vkCmdPushConstants(cmd, playout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(PC), &pcv);
        VkBuffer bufs[2] = {terrainVB.buf, fr.terrainInst.buf};
        VkDeviceSize offs[2] = {0, 0};
        vkCmdBindVertexBuffers(cmd, 0, 2, bufs, offs);
        vkCmdBindIndexBuffer(cmd, terrainIB.buf, 0, VK_INDEX_TYPE_UINT32);
        for (int i = 0; i < 5; ++i)
            if (ranges[i].count)
                vkCmdDrawIndexed(cmd, terrainSub[i].indexCount, ranges[i].count, terrainSub[i].firstIndex, 0, ranges[i].first);
    };
    auto bindMesh = [&](VkPipeline p, int cascade) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, p);
        PC pcv;
        pcv.c.x = cascade;
        vkCmdPushConstants(cmd, playout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(PC), &pcv);
        VkBuffer bufs[2] = {meshVB.buf, fr.inst.buf};
        VkDeviceSize offs[2] = {0, 0};
        vkCmdBindVertexBuffers(cmd, 0, 2, bufs, offs);
        vkCmdBindIndexBuffer(cmd, meshIB.buf, 0, VK_INDEX_TYPE_UINT32);
    };
    auto drawRef = [&](const MeshRef& m, Range r) {
        if (m.indexCount && r.count) vkCmdDrawIndexed(cmd, m.indexCount, r.count, m.firstIndex, m.vertexOffset, r.first);
    };
    auto drawObjects = [&](Range (*ranges)[4], bool leaves) {
        for (int t = 0; t < NTYPES; ++t)
            for (int l = 0; l < 4; ++l) drawRef(leaves ? typeLeaves[t][l] : typeMesh[t][l], ranges[t][l]);
    };

    BarrierBatch bb;
    // ---- shadow cascades
    bb.add(shadowMap.img, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL);
    bb.flush(cmd);
    for (int c = 0; c < 3; ++c) {
        VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        da.imageView = shadowMap.layerViews[c];
        da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        da.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        da.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        da.clearValue.depthStencil = {1.0f, 0};
        VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
        ri.renderArea = {{0, 0}, {uint32_t(set.shadowRes), uint32_t(set.shadowRes)}};
        ri.layerCount = 1;
        ri.pDepthAttachment = &da;
        vkCmdBeginRendering(cmd, &ri);
        setViewport(set.shadowRes, set.shadowRes);
        vkCmdSetDepthBias(cmd, 1.0f, 0.0f, 1.75f);
        drawTerrain(pTerrainShadow, tShadow, c);
        vkCmdSetDepthBias(cmd, 1.0f, 0.0f, 1.75f);
        bindMesh(pMeshShadow, c);
        vkCmdSetDepthBias(cmd, 1.0f, 0.0f, 1.75f);
        drawObjects(oShadow[c], false);
        drawRef(structMesh, Range{0, 1});
        bindMesh(pFoliageShadow, c);
        vkCmdSetDepthBias(cmd, 1.0f, 0.0f, 1.75f);
        drawObjects(oShadow[c], true);
        vkCmdEndRendering(cmd);
    }
    bb.add(shadowMap.img, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

    // ---- main pass
    bool ms = msaa != VK_SAMPLE_COUNT_1_BIT;
    if (ms) {
        bb.add(msColor.img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        bb.add(msDepth.img, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL);
    }
    bb.add(hdr.img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    bb.add(depthR.img, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL);
    bb.flush(cmd);
    {
        VkRenderingAttachmentInfo ca{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        ca.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        ca.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        ca.clearValue.color = {{0, 0, 0, 1}};
        VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        da.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        da.clearValue.depthStencil = {0.0f, 0};
        if (ms) {
            ca.imageView = msColor.view;
            ca.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
            ca.resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;
            ca.resolveImageView = hdr.view;
            ca.resolveImageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            da.imageView = msDepth.view;
            da.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
            da.resolveMode = VK_RESOLVE_MODE_SAMPLE_ZERO_BIT;
            da.resolveImageView = depthR.view;
            da.resolveImageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        } else {
            ca.imageView = hdr.view;
            ca.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            da.imageView = depthR.view;
            da.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        }
        VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
        ri.renderArea = {{0, 0}, {W, H}};
        ri.layerCount = 1;
        ri.colorAttachmentCount = 1;
        ri.pColorAttachments = &ca;
        ri.pDepthAttachment = &da;
        vkCmdBeginRendering(cmd, &ri);
        setViewport(W, H);
        drawTerrain(pTerrain, tMain, -1);
        bindMesh(pMesh, -1);
        drawObjects(oMain, false);
        drawRef(structMesh, Range{0, 1});
        bindMesh(pFoliage, -1);
        drawObjects(oMain, true);
        if (!grassTiles.empty()) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pGrass);
            for (auto& g : grassTiles) {
                PC pcv;
                pcv.a = vec4(g.x0, g.z0, 8.0f, g.count);
                pcv.b = vec4(g.widthScale, set.grassDistance, atm.grassHeight, 0);
                vkCmdPushConstants(cmd, playout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(PC), &pcv);
                vkCmdDraw(cmd, 15, uint32_t(std::ceil(g.count)), 0, 0);
            }
        }
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pSky);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRendering(cmd);
    }

    // ---- copy scene for refraction / SSR
    bb.add(hdr.img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    bb.add(depthR.img, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    bb.add(hdrCopy.img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    bb.add(depthCopy.img, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    bb.flush(cmd);
    {
        VkImageCopy c{};
        c.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        c.dstSubresource = c.srcSubresource;
        c.extent = {W, H, 1};
        vkCmdCopyImage(cmd, hdr.img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, hdrCopy.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
        c.srcSubresource.aspectMask = c.dstSubresource.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
        vkCmdCopyImage(cmd, depthR.img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, depthCopy.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
    }
    bb.add(hdr.img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    bb.add(depthR.img, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL);
    bb.add(hdrCopy.img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    bb.add(depthCopy.img, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    bb.flush(cmd);

    // ---- water
    {
        VkRenderingAttachmentInfo ca{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        ca.imageView = hdr.view;
        ca.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        ca.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        ca.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        da.imageView = depthR.view;
        da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        da.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        da.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
        ri.renderArea = {{0, 0}, {W, H}};
        ri.layerCount = 1;
        ri.colorAttachmentCount = 1;
        ri.pColorAttachments = &ca;
        ri.pDepthAttachment = &da;
        vkCmdBeginRendering(cmd, &ri);
        setViewport(W, H);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pWater);
        PC pcv;
        vkCmdPushConstants(cmd, playout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(PC), &pcv);
        vkCmdBindVertexBuffers(cmd, 0, 1, &meshVB.buf, &zero);
        vkCmdBindIndexBuffer(cmd, meshIB.buf, 0, VK_INDEX_TYPE_UINT32);
        vkCmdDrawIndexed(cmd, waterMesh.indexCount, 1, waterMesh.firstIndex, waterMesh.vertexOffset, 0);
        vkCmdEndRendering(cmd);
    }
    bb.add(hdr.img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    bb.add(depthR.img, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    VkImage swapImg = vk->swapImages[imgIdx];
    bb.add(swapImg, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    bb.flush(cmd);

    // ---- post
    {
        VkRenderingAttachmentInfo ca{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        ca.imageView = vk->swapViews[imgIdx];
        ca.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        ca.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        ca.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
        ri.renderArea = {{0, 0}, {W, H}};
        ri.layerCount = 1;
        ri.colorAttachmentCount = 1;
        ri.pColorAttachments = &ca;
        vkCmdBeginRendering(cmd, &ri);
        setViewport(W, H);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pPost);
        PC pcv;
        vkCmdPushConstants(cmd, playout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(PC), &pcv);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRendering(cmd);
    }
    if (screenshotPath) {
        bb.add(swapImg, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        bb.flush(cmd);
        VkBufferImageCopy r{};
        r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        r.imageExtent = {W, H, 1};
        vkCmdCopyImageToBuffer(cmd, swapImg, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, readback.buf, 1, &r);
        bb.add(swapImg, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
    } else {
        bb.add(swapImg, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
    }
    bb.flush(cmd);
    vkEndCommandBuffer(cmd);

    VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.waitSemaphoreCount = 1;
    si.pWaitSemaphores = &fr.imageAvail;
    si.pWaitDstStageMask = &waitStage;
    si.commandBufferCount = 1;
    si.pCommandBuffers = &cmd;
    si.signalSemaphoreCount = 1;
    si.pSignalSemaphores = &renderDone[imgIdx];
    VK_CHECK(vkQueueSubmit(vk->queue, 1, &si, fr.fence));

    VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    pi.waitSemaphoreCount = 1;
    pi.pWaitSemaphores = &renderDone[imgIdx];
    pi.swapchainCount = 1;
    pi.pSwapchains = &vk->swapchain;
    pi.pImageIndices = &imgIdx;
    VkResult pr = vkQueuePresentKHR(vk->queue, &pi);

    if (screenshotPath) {
        VK_CHECK(vkWaitForFences(vk->device, 1, &fr.fence, VK_TRUE, UINT64_MAX));
        vmaInvalidateAllocation(vk->vma, readback.alloc, 0, VK_WHOLE_SIZE);
        bool bgra = vk->swapFormat == VK_FORMAT_B8G8R8A8_SRGB || vk->swapFormat == VK_FORMAT_B8G8R8A8_UNORM;
        savePNG(screenshotPath, int(W), int(H), (const uint8_t*)readback.mapped, bgra);
        std::printf("saved %s\n", screenshotPath);
    }
    frameIdx = (frameIdx + 1) % FRAMES;
    ++frameCounter;
    if (pr == VK_ERROR_OUT_OF_DATE_KHR || pr == VK_SUBOPTIMAL_KHR) return false;
    return true;
}

void Renderer::shutdown() {
    vkDeviceWaitIdle(vk->device);
    destroyTargets();
    for (auto& f : frames) {
        vkDestroyCommandPool(vk->device, f.pool, nullptr);
        vkDestroyFence(vk->device, f.fence, nullptr);
        vkDestroySemaphore(vk->device, f.imageAvail, nullptr);
        vk->destroyBuffer(f.ubo);
        vk->destroyBuffer(f.inst);
        vk->destroyBuffer(f.terrainInst);
    }
    VkPipeline ps[] = {pTerrain, pTerrainShadow, pMesh, pMeshShadow, pFoliage, pFoliageShadow, pGrass, pSky, pWater, pPost};
    for (auto p : ps) vkDestroyPipeline(vk->device, p, nullptr);
    vkDestroyPipelineLayout(vk->device, playout, nullptr);
    vkDestroyDescriptorPool(vk->device, dpool, nullptr);
    vkDestroyDescriptorSetLayout(vk->device, dsl, nullptr);
    vk->destroyImage(heightTex);
    vk->destroyImage(splatTex);
    vk->destroyImage(noiseTex);
    vk->destroyImage(foliageTex);
    vk->destroyImage(shadowMap);
    vk->destroyBuffer(meshVB);
    vk->destroyBuffer(meshIB);
    vk->destroyBuffer(terrainVB);
    vk->destroyBuffer(terrainIB);
    VkSampler ss[] = {sLinearClamp, sLinearRepeat, sShadow, sNearest};
    for (auto s : ss) vkDestroySampler(vk->device, s, nullptr);
}

import os
os.chdir(os.path.join(os.path.dirname(__file__), '..'))
BS = chr(92)


def patch(path, pairs):
    s = open(path, encoding='utf-8').read()
    for old, new in pairs:
        if old not in s:
            raise SystemExit('NOT FOUND in %s:\n%s' % (path, old))
        s = s.replace(old, new, 1)
    open(path, 'w', encoding='utf-8').write(s)


patch('src/world.h', [(
    "    std::vector<float> wdist;  // signed distance to water edge (HRES^2)",
    "    std::vector<float> wdist;  // signed distance to water edge (HRES^2)\n"
    "    std::vector<float> carve;  // canyon rock factor from carving (HRES^2, freed after generation)")])

patch('src/world.cpp', [
("""                const float P = 12.f, Hs = 14.f;
                float tt = x2 / P;
                float terr = Hs * (std::floor(tt) + smoothstepf(0.5f, 1.0f, tt - std::floor(tt))) + 0.1f * x2;""",
"""                // irregular cliff bands: tall steep risers, narrow ledges, phase warped by noise
                const float P = 11.f, Hs = 19.f;
                float ph = pn.fbm(px / 140.f + 3.f, pz / 140.f - 7.f, 2) * 1.2f;
                float tt = x2 / P + ph;
                float fr = tt - std::floor(tt);
                float terr = Hs * (std::floor(tt) + smoothstepf(0.22f, 0.95f, fr) - ph) + 0.15f * x2;
                terr = std::max(terr, 0.0f);"""),
("""            float w = smoothstepf(Rc, Rc * 0.85f, d);
            h[idx] = glm::mix(h0, nh, w);
        }
    });
}""",
"""            float w = smoothstepf(Rc, Rc * 0.85f, d);
            h[idx] = glm::mix(h0, nh, w);
            carve[idx] = canyon * smoothstepf(2.0f, 7.0f, h0 - h[idx]) * smoothstepf(0.0f, 6.0f, dd - 4.0f);
        }
    });
}"""),
("""            float hw = glm::mix(A.halfW, B.halfW, f);
            float canyon = glm::mix(A.canyon, B.canyon, f);
            float Rc = glm::mix(150.f, 330.f, canyon);""",
"""            float hw = glm::mix(A.halfW, B.halfW, f);
            float canyon = glm::mix(A.canyon, B.canyon, f);
            float Rc = glm::mix(150.f, 330.f, canyon);
            hw *= 1.0f + 0.35f * pn.noise(texelX(x) / 9.0f, texelX(z) / 9.0f);"""),
("""    wdist.assign(size_t(HRES) * HRES, 1e4f);""",
"""    wdist.assign(size_t(HRES) * HRES, 1e4f);
    carve.assign(size_t(HRES) * HRES, 0.0f);"""),
("""    if (wd < 2.5f) f = 0.0f;
    return glm::clamp(f, 0.0f, 1.0f);""",
"""    if (wd < 2.5f) f = 0.0f;
    f *= 1.0f - 0.85f * sample(carve, x, z);
    return glm::clamp(f, 0.0f, 1.0f);"""),
("float f = smoothstepf(-0.10f, 0.20f, n);", "float f = smoothstepf(-0.14f, 0.12f, n);"),
("""            splat[o + 3] = uint8_t(smoothstepf(0.5f, 0.72f, fl) * 255.0f + 0.5f);""",
"""            float cr = std::max(std::max(carve[size_t(fz) * HRES + fx], carve[size_t(fz) * HRES + fx + 1]),
                                std::max(carve[size_t(fz + 1) * HRES + fx], carve[size_t(fz + 1) * HRES + fx + 1]));
            float a = cr > 0.02f ? 0.5f + 0.5f * cr : 0.5f * smoothstepf(0.5f, 0.72f, fl);
            splat[o + 3] = uint8_t(a * 255.0f + 0.5f);"""),
("""    buildWaterMesh();
    hMin = 1e9f; hMax = -1e9f;""",
"""    buildWaterMesh();
    carve.clear();
    carve.shrink_to_fit();
    hMin = 1e9f; hMax = -1e9f;"""),
])

patch('shaders/terrain.frag', [
("""    float bare = sp.g, forest = sp.b;""",
"""    float bare = sp.g, forest = sp.b;
    float canyonRock = smoothstep(0.52, 0.8, sp.a);"""),
("""    vec3 grass = mix(vec3(0.055, 0.10, 0.022), vec3(0.10, 0.135, 0.035), nA.r);
    grass = mix(grass, vec3(0.16, 0.15, 0.065), smoothstep(0.55, 0.85, nC.g) * 0.55);""",
"""    vec3 grass = mix(vec3(0.032, 0.062, 0.013), vec3(0.065, 0.09, 0.022), nA.r);
    grass = mix(grass, vec3(0.11, 0.10, 0.045), smoothstep(0.55, 0.85, nC.g) * 0.5);"""),
("""    vec3 gravel = mix(vec3(0.26, 0.245, 0.22), vec3(0.40, 0.37, 0.33), nD.b) * (0.8 + 0.4 * nD.g);""",
"""    vec3 gravel = mix(vec3(0.13, 0.12, 0.105), vec3(0.24, 0.22, 0.19), nD.b) * (0.75 + 0.5 * nD.g);"""),
("""    float shoreW = 1.0 - smoothstep(0.3, 2.8 + nB.b * 1.5, wd);""",
"""    float shoreW = 1.0 - smoothstep(0.0, 0.8 + nB.b * 1.8, wd + (nA.g - 0.5) * 1.5);"""),
("""    float rockW = smoothstep(0.30, 0.44, slope + (nB.b - 0.5) * 0.16);""",
"""    float rockW = smoothstep(0.30, 0.44, slope + (nB.b - 0.5) * 0.16);
    rockW = max(rockW, canyonRock * smoothstep(0.35, 0.6, canyonRock + (nA.b - 0.5) * 0.5));"""),
])

patch('shaders/grass.vert', [
("bool isFlower = hash12(xz * 3.7 + 9.1) < sp.a * 0.03 + 0.0015;",
 "float flowers = sp.a < 0.5 ? sp.a * 2.0 : 0.0;\n    bool isFlower = hash12(xz * 3.7 + 9.1) < flowers * 0.03 + 0.0015;"),
("mix(1.0, 0.3, smoothstep(0.3, 0.8, sp.b));",
 "mix(1.0, 0.3, smoothstep(0.3, 0.8, sp.b)) * (1.0 - smoothstep(0.55, 0.75, sp.a));"),
])

patch('shaders/sky.frag', [(
"""    vec2 q = (p + w) / 9000.0;
    float n = texture(uNoise, q).r * 0.5 + texture(uNoise, q * 2.7 + 0.31).g * 0.3 + texture(uNoise, q * 7.3 + 0.77).a * 0.2;
    float b = texture(uNoise, q * 1.9 + 0.5).b;
    n = n * (0.75 + 0.5 * b);""",
"""    vec2 q = (p + w) / 26000.0;
    float b = texture(uNoise, q * 1.3 + 0.5).b;
    float n = texture(uNoise, q).r * 0.45 + b * 0.35 + texture(uNoise, q * 3.1 + 0.31).g * 0.13 + texture(uNoise, q * 9.7 + 0.77).a * 0.07;""")])

patch('src/main.cpp', [
("""        if (cam.pos.y <= 0.0f) cam.pos.y = world.height(cam.pos.x, cam.pos.z) + 1.75f;""",
"""        if (cam.pos.y == 0.0f) cam.pos.y = world.height(cam.pos.x, cam.pos.z) + 1.75f;
        else if (cam.pos.y < 0.0f) cam.pos.y = world.height(cam.pos.x, cam.pos.z) - cam.pos.y;"""),
("""        if (!renderer.drawFrame(cam, use, time, shot)) needResize = true;
        ++frame;""",
"""        if (shotMode && frame == 5) benchStart = std::chrono::steady_clock::now();
        if (shotMode && frame == shotFrames) {
            double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - benchStart).count() /
                        std::max(1, shotFrames - 5);
            const FrameStats& s = renderer.stats;
            std::printf("avg frame %.2f ms (%.0f fps) | terrain nodes %u | trees %u/%u/%u/%u | rocks %u | grass %u | shadow inst %u""" + BS + """n",
                        ms, 1000.0 / ms, s.terrainNodes, s.trees[0], s.trees[1], s.trees[2], s.trees[3], s.rocks, s.grassBlades, s.shadowInst);
        }
        if (!renderer.drawFrame(cam, use, time, shot)) needResize = true;
        ++frame;"""),
("""    bool shotMode = !shotPath.empty();""",
"""    bool shotMode = !shotPath.empty();
    auto benchStart = std::chrono::steady_clock::now();"""),
("(y<=0 : place on ground)", "(y=0: on ground, y<0: -y metres above ground)"),
])
print('ok')

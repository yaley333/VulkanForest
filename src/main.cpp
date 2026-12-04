#include "renderer.h"
#include <SDL3/SDL.h>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>

#ifndef SHADER_DIR
#define SHADER_DIR "shaders"
#endif

static Atmosphere makePreset(int id, float V) {
    Atmosphere a{};
    if (id == 0) {  // misty overcast meadow (reference 1)
        a.sunElev = 24; a.sunAzim = 210;
        a.sunColor = vec3(1.0f, 0.96f, 0.92f) * 0.55f;
        a.zenith = vec3(0.40f, 0.41f, 0.47f);
        a.horizon = vec3(0.52f, 0.52f, 0.57f);
        a.ground = vec3(0.10f, 0.11f, 0.09f);
        a.ambient = vec3(0.50f, 0.52f, 0.60f);
        a.ambientI = 1.15f;
        a.fog1Col = vec3(0.46f, 0.46f, 0.52f);
        a.fog1Dens = 0.0045f; a.fog1Fall = 0.0035f; a.fog1Base = V;
        a.mieG = 0.6f; a.sunInscatter = 0.12f;
        a.fog2Col = vec3(0.50f, 0.50f, 0.55f);
        a.fog2Dens = 0.02f; a.fog2Fall = 0.025f; a.fog2Base = V + 15.0f;
        a.cloudCover = 1.0f; a.cloudSoft = 0.6f; a.cloudSpeed = 0.5f;
        a.wind = 0.6f;
        a.exposure = 1.05f; a.saturation = 0.8f; a.contrast = 1.03f; a.vignette = 0.25f;
        a.tint = vec3(0.97f, 0.97f, 1.03f);
        a.volumetric = 0.0f; a.windowGlow = 0.05f; a.grassHeight = 1.0f;
    } else if (id == 1) {  // sunny hazy valley (reference 2)
        a.sunElev = 38; a.sunAzim = 140;
        a.sunColor = vec3(1.0f, 0.95f, 0.86f) * 2.4f;
        a.zenith = vec3(0.16f, 0.32f, 0.62f);
        a.horizon = vec3(0.60f, 0.70f, 0.82f);
        a.ground = vec3(0.18f, 0.20f, 0.13f);
        a.ambient = vec3(0.42f, 0.55f, 0.78f);
        a.ambientI = 0.85f;
        a.fog1Col = vec3(0.52f, 0.62f, 0.76f);
        a.fog1Dens = 0.00035f; a.fog1Fall = 0.0022f; a.fog1Base = V;
        a.mieG = 0.75f; a.sunInscatter = 0.25f;
        a.fog2Col = vec3(0.78f, 0.82f, 0.88f);
        a.fog2Dens = 0.006f; a.fog2Fall = 0.04f; a.fog2Base = V;
        a.cloudCover = 0.42f; a.cloudSoft = 0.25f; a.cloudSpeed = 1.0f;
        a.wind = 1.3f;
        a.exposure = 0.9f; a.saturation = 1.08f; a.contrast = 1.06f; a.vignette = 0.2f;
        a.tint = vec3(1.0f, 1.0f, 0.98f);
        a.volumetric = 0.5f; a.windowGlow = 0.0f; a.grassHeight = 1.1f;
    } else {  // golden evening
        a.sunElev = 6; a.sunAzim = 255;
        a.sunColor = vec3(1.0f, 0.58f, 0.28f) * 2.4f;
        a.zenith = vec3(0.18f, 0.22f, 0.40f);
        a.horizon = vec3(0.85f, 0.60f, 0.42f);
        a.ground = vec3(0.13f, 0.10f, 0.08f);
        a.ambient = vec3(0.40f, 0.40f, 0.55f);
        a.ambientI = 0.6f;
        a.fog1Col = vec3(0.55f, 0.48f, 0.48f);
        a.fog1Dens = 0.0006f; a.fog1Fall = 0.003f; a.fog1Base = V;
        a.mieG = 0.8f; a.sunInscatter = 0.5f;
        a.fog2Col = vec3(0.65f, 0.56f, 0.52f);
        a.fog2Dens = 0.006f; a.fog2Fall = 0.04f; a.fog2Base = V + 4.0f;
        a.cloudCover = 0.5f; a.cloudSoft = 0.3f; a.cloudSpeed = 0.6f;
        a.wind = 0.5f;
        a.exposure = 1.15f; a.saturation = 1.05f; a.contrast = 1.08f; a.vignette = 0.3f;
        a.tint = vec3(1.04f, 1.0f, 0.95f);
        a.volumetric = 1.0f; a.windowGlow = 0.6f; a.grassHeight = 1.0f;
    }
    return a;
}

static const char* presetName[3] = {"Misty", "Sunny", "Evening"};

int main(int argc, char** argv) {
    Settings set;
    set.shaderDir = SHADER_DIR;
    std::string shotPath;
    int shotFrames = 30;
    int preset = 1;
    bool haveCam = false;
    float camArgs[5] = {0, 0, 0, 0, 0};
    float fixedTime = -1.0f;
    uint32_t seed = 1337;
    bool noVol = false, noGrass = false;
    int fullscreenArg = -1;  // -1: auto (fullscreen unless screenshot mode)
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&]() { return i + 1 < argc ? std::string(argv[++i]) : std::string(); };
        if (a == "--width") set.width = std::stoi(next());
        else if (a == "--height") set.height = std::stoi(next());
        else if (a == "--msaa") set.msaa = std::stoi(next());
        else if (a == "--shadow") set.shadowRes = std::stoi(next());
        else if (a == "--novsync") set.vsync = false;
        else if (a == "--validation") set.validation = true;
        else if (a == "--grass") set.grassDensity = std::stof(next());
        else if (a == "--preset") preset = std::clamp(std::stoi(next()) - 1, 0, 2);
        else if (a == "--screenshot") shotPath = next();
        else if (a == "--frames") shotFrames = std::stoi(next());
        else if (a == "--time") fixedTime = std::stof(next());
        else if (a == "--seed") seed = uint32_t(std::stoul(next()));
        else if (a == "--shaders") set.shaderDir = next();
        else if (a == "--novol") noVol = true;
        else if (a == "--fullscreen") fullscreenArg = 1;
        else if (a == "--windowed") fullscreenArg = 0;
        else if (a == "--nograss") noGrass = true;
        else if (a == "--cam") {
            std::string s = next();
            std::sscanf(s.c_str(), "%f,%f,%f,%f,%f", &camArgs[0], &camArgs[1], &camArgs[2], &camArgs[3], &camArgs[4]);
            haveCam = true;
        } else if (a == "--help") {
            std::printf("ForestVulkan options:\n  --fullscreen | --windowed  --width W --height H --msaa 1|2|4|8 --shadow RES --novsync --validation\n"
                        "  --grass DENSITY --preset 1|2|3 --screenshot file.png --frames N --time T --seed S\n"
                        "  --cam x,y,z,yawDeg,pitchDeg   (y=0: on ground, y<0: -y metres above ground)\n");
            return 0;
        }
    }

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    std::printf("Generating world...\n");
    World world;
    world.generate(seed);

    bool fullscreen = fullscreenArg < 0 ? shotPath.empty() : fullscreenArg == 1;
    SDL_WindowFlags wflags = SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE;
    if (fullscreen) wflags |= SDL_WINDOW_FULLSCREEN;  // borderless desktop fullscreen (no display mode change)
    SDL_Window* win = SDL_CreateWindow("Forest Vulkan", set.width, set.height, wflags);
    if (!win) {
        std::fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        return 1;
    }
    VkCore vk;
    vk.init(win, set.validation);
    int pw = set.width, ph = set.height;
    SDL_GetWindowSizeInPixels(win, &pw, &ph);
    vk.createSwapchain(uint32_t(pw), uint32_t(ph), set.vsync);
    std::printf("Uploading GPU resources...\n");
    Renderer renderer;
    renderer.init(&vk, &world, set);
    if (noVol) renderer.volumetricEnabled = false;
    if (noGrass) renderer.grassEnabled = false;

    Camera cam;
    cam.pos = world.spawnPos;
    cam.yaw = world.spawnYaw;
    cam.pitch = world.spawnPitch;
    if (haveCam) {
        cam.pos = vec3(camArgs[0], camArgs[1], camArgs[2]);
        if (cam.pos.y == 0.0f) cam.pos.y = world.height(cam.pos.x, cam.pos.z) + 1.75f;
        else if (cam.pos.y < 0.0f) cam.pos.y = world.height(cam.pos.x, cam.pos.z) - cam.pos.y;
        cam.yaw = glm::radians(camArgs[3]);
        cam.pitch = glm::radians(camArgs[4]);
    }
    Atmosphere presets[3];
    for (int i = 0; i < 3; ++i) presets[i] = makePreset(i, world.valleyLevel);
    Atmosphere atm = presets[preset];
    float sunAzOff = 0.0f, sunElOff = 0.0f;

    bool running = true, walk = false, needResize = false, mouseLook = false;
    bool f12 = false;
    int shotCounter = 0;
    float time = fixedTime >= 0 ? fixedTime : 0.0f;
    auto last = std::chrono::steady_clock::now();
    double fpsAcc = 0;
    int fpsFrames = 0;
    int frame = 0;
    bool shotMode = !shotPath.empty();
    auto benchStart = std::chrono::steady_clock::now();
    std::printf("Controls: RMB look, WASD/QE move, Shift fast, F walk/fly, 1/2/3 presets, V volumetrics, G grass,\n"
                "          arrows: sun, F11/Alt+Enter fullscreen, F12 screenshot, Esc quit\n");

    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_QUIT) running = false;
            else if (e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED || e.type == SDL_EVENT_WINDOW_ENTER_FULLSCREEN ||
                     e.type == SDL_EVENT_WINDOW_LEAVE_FULLSCREEN)
                needResize = true;
            else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_RIGHT) {
                mouseLook = true;
                SDL_SetWindowRelativeMouseMode(win, true);
            } else if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.button == SDL_BUTTON_RIGHT) {
                mouseLook = false;
                SDL_SetWindowRelativeMouseMode(win, false);
            } else if (e.type == SDL_EVENT_MOUSE_MOTION && mouseLook) {
                cam.yaw += e.motion.xrel * 0.0025f;
                cam.pitch = glm::clamp(cam.pitch - e.motion.yrel * 0.0025f, -1.5f, 1.5f);
            } else if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
                switch (e.key.key) {
                    case SDLK_ESCAPE: running = false; break;
                    case SDLK_RETURN:
                        if (!(e.key.mod & SDL_KMOD_ALT)) break;
                        [[fallthrough]];
                    case SDLK_F11:
                        fullscreen = !fullscreen;
                        SDL_SetWindowFullscreen(win, fullscreen);
                        needResize = true;
                        break;
                    case SDLK_1: preset = 0; break;
                    case SDLK_2: preset = 1; break;
                    case SDLK_3: preset = 2; break;
                    case SDLK_F: walk = !walk; break;
                    case SDLK_V: renderer.volumetricEnabled = !renderer.volumetricEnabled; break;
                    case SDLK_G: renderer.grassEnabled = !renderer.grassEnabled; break;
                    case SDLK_F12: f12 = true; break;
                    case SDLK_P:
                        std::printf("camera: --cam %.1f,%.1f,%.1f,%.1f,%.1f\n", cam.pos.x, cam.pos.y, cam.pos.z,
                                    glm::degrees(cam.yaw), glm::degrees(cam.pitch));
                        break;
                    default: break;
                }
            }
        }
        auto now = std::chrono::steady_clock::now();
        float dt = std::chrono::duration<float>(now - last).count();
        last = now;
        dt = std::min(dt, 0.1f);
        if (shotMode) dt = 1.0f / 60.0f;
        time += dt;

        const bool* ks = SDL_GetKeyboardState(nullptr);
        vec3 fwd = cam.forward();
        vec3 right = glm::normalize(glm::cross(fwd, vec3(0, 1, 0)));
        float speed = 9.0f * (ks[SDL_SCANCODE_LSHIFT] ? 7.0f : 1.0f) * (ks[SDL_SCANCODE_LCTRL] ? 0.25f : 1.0f);
        vec3 mv(0);
        vec3 f2 = walk ? glm::normalize(vec3(fwd.x, 0, fwd.z)) : fwd;
        if (ks[SDL_SCANCODE_W]) mv += f2;
        if (ks[SDL_SCANCODE_S]) mv -= f2;
        if (ks[SDL_SCANCODE_D]) mv += right;
        if (ks[SDL_SCANCODE_A]) mv -= right;
        if (!walk && ks[SDL_SCANCODE_E]) mv.y += 1;
        if (!walk && ks[SDL_SCANCODE_Q]) mv.y -= 1;
        if (glm::length(mv) > 0) cam.pos += glm::normalize(mv) * speed * (walk ? 0.35f : 1.0f) * dt;
        if (ks[SDL_SCANCODE_LEFT]) sunAzOff -= 30.0f * dt;
        if (ks[SDL_SCANCODE_RIGHT]) sunAzOff += 30.0f * dt;
        if (ks[SDL_SCANCODE_UP]) sunElOff += 15.0f * dt;
        if (ks[SDL_SCANCODE_DOWN]) sunElOff -= 15.0f * dt;
        float lim = world.size * 0.5f - 50.0f;
        cam.pos.x = glm::clamp(cam.pos.x, -lim, lim);
        cam.pos.z = glm::clamp(cam.pos.z, -lim, lim);
        float gh = world.height(cam.pos.x, cam.pos.z);
        if (walk) cam.pos.y = gh + 1.75f;
        else cam.pos.y = std::max(cam.pos.y, gh + 0.4f);

        Atmosphere target = presets[preset];
        if (shotMode) atm = target;
        else atm = lerp(atm, target, 1.0f - std::exp(-dt * 1.5f));
        Atmosphere use = atm;
        use.sunAzim += sunAzOff;
        use.sunElev = glm::clamp(use.sunElev + sunElOff, -5.0f, 89.0f);

        if (needResize) {
            int w = 0, h = 0;
            SDL_GetWindowSizeInPixels(win, &w, &h);
            if (w > 0 && h > 0) {
                vkDeviceWaitIdle(vk.device);
                vk.destroySwapchain();
                vk.createSwapchain(uint32_t(w), uint32_t(h), set.vsync);
                renderer.resize();
                needResize = false;
            } else {
                SDL_Delay(50);
                continue;
            }
        }

        const char* shot = nullptr;
        std::string f12Name;
        if (shotMode && frame == shotFrames) shot = shotPath.c_str();
        if (f12) {
            f12Name = "screenshot_" + std::to_string(shotCounter++) + ".png";
            shot = f12Name.c_str();
            f12 = false;
        }
        if (shotMode && frame == 5) benchStart = std::chrono::steady_clock::now();
        if (shotMode && frame == shotFrames) {
            double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - benchStart).count() /
                        std::max(1, shotFrames - 5);
            const FrameStats& s = renderer.stats;
            std::printf("avg frame %.2f ms (%.0f fps) | terrain nodes %u | trees %u/%u/%u/%u | rocks %u | grass %u | shadow inst %u\n",
                        ms, 1000.0 / ms, s.terrainNodes, s.trees[0], s.trees[1], s.trees[2], s.trees[3], s.rocks, s.grassBlades, s.shadowInst);
        }
        if (!renderer.drawFrame(cam, use, time, shot)) needResize = true;
        ++frame;
        if (shotMode && frame > shotFrames) break;

        fpsAcc += dt;
        ++fpsFrames;
        if (fpsAcc > 0.5) {
            const FrameStats& s = renderer.stats;
            char title[256];
            std::snprintf(title, sizeof(title), "Forest Vulkan | %.0f fps | %s | trees %u/%u/%u/%u grass %uk | %s",
                          fpsFrames / fpsAcc, presetName[preset], s.trees[0], s.trees[1], s.trees[2], s.trees[3],
                          s.grassBlades / 1000, walk ? "walk" : "fly");
            SDL_SetWindowTitle(win, title);
            fpsAcc = 0;
            fpsFrames = 0;
        }
    }
    vkDeviceWaitIdle(vk.device);
    renderer.shutdown();
    vk.shutdown();
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}

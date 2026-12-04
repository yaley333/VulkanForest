import os
os.chdir(os.path.join(os.path.dirname(__file__), '..'))


def patch(p, a, b):
    s = open(p, encoding='utf-8').read()
    if a not in s:
        raise SystemExit('NOT FOUND in %s:\n%s' % (p, a))
    s = s.replace(a, b, 1)
    open(p, 'w', encoding='utf-8').write(s)


p = 'src/main.cpp'
patch(p, '  --width W --height H --msaa', '  --fullscreen | --windowed  --width W --height H --msaa')
patch(p, '''    SDL_Window* win = SDL_CreateWindow("Forest Vulkan", set.width, set.height, SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE);''',
'''    bool fullscreen = fullscreenArg < 0 ? shotPath.empty() : fullscreenArg == 1;
    SDL_WindowFlags wflags = SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE;
    if (fullscreen) wflags |= SDL_WINDOW_FULLSCREEN;  // borderless desktop fullscreen (no display mode change)
    SDL_Window* win = SDL_CreateWindow("Forest Vulkan", set.width, set.height, wflags);''')
patch(p, '''            else if (e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) needResize = true;''',
'''            else if (e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED || e.type == SDL_EVENT_WINDOW_ENTER_FULLSCREEN ||
                     e.type == SDL_EVENT_WINDOW_LEAVE_FULLSCREEN)
                needResize = true;''')
patch(p, '''                    case SDLK_ESCAPE: running = false; break;''', '''                    case SDLK_ESCAPE: running = false; break;
                    case SDLK_RETURN:
                        if (!(e.key.mod & SDL_KMOD_ALT)) break;
                        [[fallthrough]];
                    case SDLK_F11:
                        fullscreen = !fullscreen;
                        SDL_SetWindowFullscreen(win, fullscreen);
                        needResize = true;
                        break;''')
patch(p, 'arrows: sun, F12 screenshot, Esc quit', 'arrows: sun, F11/Alt+Enter fullscreen, F12 screenshot, Esc quit')
print('ok')

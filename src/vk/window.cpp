#include "vk/window.hpp"

#include <algorithm>

#include "core/log.hpp"
#include "vk/vk_common.hpp"

#ifdef EH_WITH_SDL
#include <SDL.h>
#include <SDL_vulkan.h>
#endif

namespace eh::vk {

Window::~Window() { shutdown(); }

#ifdef EH_WITH_SDL

void Window::updateDrawableSize() {
    int drawableWidth = 0;
    int drawableHeight = 0;
    SDL_Vulkan_GetDrawableSize(static_cast<SDL_Window*>(window_), &drawableWidth, &drawableHeight);
    width_ = static_cast<uint32_t>(std::max(drawableWidth, 1));
    height_ = static_cast<uint32_t>(std::max(drawableHeight, 1));
}

bool Window::init(const std::string& title, uint32_t width, uint32_t height, std::string& error) {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0) {
        error = std::string("SDL_Init failed: ") + SDL_GetError();
        return false;
    }
    SDL_Window* window = SDL_CreateWindow(title.c_str(), SDL_WINDOWPOS_CENTERED,
                                          SDL_WINDOWPOS_CENTERED, static_cast<int>(width),
                                          static_cast<int>(height),
                                          SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE |
                                              SDL_WINDOW_ALLOW_HIGHDPI);
    if (window == nullptr) {
        error = std::string("SDL_CreateWindow failed: ") + SDL_GetError();
        SDL_Quit();
        return false;
    }
    window_ = window;
    updateDrawableSize();
    EH_INFO("window: %ux%u drawable pixels", width_, height_);
    return true;
}

void Window::shutdown() {
    if (window_ != nullptr) {
        SDL_DestroyWindow(static_cast<SDL_Window*>(window_));
        window_ = nullptr;
        SDL_Quit();
    }
}

std::vector<const char*> Window::vulkanInstanceExtensions() const {
    unsigned int count = 0;
    if (SDL_Vulkan_GetInstanceExtensions(static_cast<SDL_Window*>(window_), &count, nullptr) ==
        SDL_FALSE) {
        throwError(std::string("SDL_Vulkan_GetInstanceExtensions failed: ") + SDL_GetError());
    }
    std::vector<const char*> extensions(count);
    if (SDL_Vulkan_GetInstanceExtensions(static_cast<SDL_Window*>(window_), &count,
                                         extensions.data()) == SDL_FALSE) {
        throwError(std::string("SDL_Vulkan_GetInstanceExtensions failed: ") + SDL_GetError());
    }
    return extensions;
}

VkSurfaceKHR Window::createSurface(VkInstance instance, std::string& error) const {
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    if (SDL_Vulkan_CreateSurface(static_cast<SDL_Window*>(window_), instance, &surface) ==
        SDL_FALSE) {
        error = std::string("SDL_Vulkan_CreateSurface failed: ") + SDL_GetError();
        return VK_NULL_HANDLE;
    }
    return surface;
}

InputState Window::poll() {
    InputState state;
    state.width = width_;
    state.height = height_;
    SDL_Event event;
    while (SDL_PollEvent(&event) != 0) {
        switch (event.type) {
            case SDL_QUIT:
                state.quit = true;
                break;
            case SDL_WINDOWEVENT:
                if (event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED ||
                    event.window.event == SDL_WINDOWEVENT_RESIZED) {
                    updateDrawableSize();
                    state.resized = true;
                    state.width = width_;
                    state.height = height_;
                }
                break;
            case SDL_MOUSEBUTTONDOWN:
                if (event.button.button == SDL_BUTTON_LEFT) {
                    dragging_ = true;
                }
                break;
            case SDL_MOUSEBUTTONUP:
                if (event.button.button == SDL_BUTTON_LEFT) {
                    dragging_ = false;
                }
                break;
            case SDL_MOUSEMOTION:
                if (dragging_) {
                    state.orbitDX += static_cast<float>(event.motion.xrel);
                    state.orbitDY += static_cast<float>(event.motion.yrel);
                }
                break;
            case SDL_MOUSEWHEEL:
                state.zoom += static_cast<float>(event.wheel.y);
                break;
            case SDL_KEYDOWN:
                if (event.key.repeat) {
                    break;
                }
                switch (event.key.keysym.sym) {
                    case SDLK_ESCAPE:
                    case SDLK_q:
                        state.quit = true;
                        break;
                    case SDLK_r:
                        state.resetCamera = true;
                        break;
                    case SDLK_SPACE:
                        state.togglePause = true;
                        break;
                    case SDLK_s:
                        state.screenshot = true;
                        break;
                    case SDLK_PLUS:
                    case SDLK_EQUALS:
                    case SDLK_KP_PLUS:
                        state.exposureDelta += 0.15f;
                        break;
                    case SDLK_MINUS:
                    case SDLK_UNDERSCORE:
                    case SDLK_KP_MINUS:
                        state.exposureDelta -= 0.15f;
                        break;
                    default:
                        break;
                }
                break;
            default:
                break;
        }
    }
    if (state.orbitDX != 0.0f || state.orbitDY != 0.0f || state.zoom != 0.0f) {
        state.cameraChanged = true;
    }
    return state;
}

void Window::setTitle(const std::string& title) {
    if (window_ != nullptr) {
        SDL_SetWindowTitle(static_cast<SDL_Window*>(window_), title.c_str());
    }
}

#else  // !EH_WITH_SDL

bool Window::init(const std::string&, uint32_t, uint32_t, std::string& error) {
    error = "this build has no interactive window support (SDL2 was not found); "
            "pass --output <file.png> to render headlessly";
    return false;
}
void Window::shutdown() {}
std::vector<const char*> Window::vulkanInstanceExtensions() const { return {}; }
VkSurfaceKHR Window::createSurface(VkInstance, std::string& error) const {
    error = "SDL2 support not compiled in";
    return VK_NULL_HANDLE;
}
InputState Window::poll() {
    InputState state;
    state.quit = true;
    return state;
}
void Window::setTitle(const std::string&) {}

#endif

}  // namespace eh::vk

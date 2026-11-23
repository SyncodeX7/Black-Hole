#pragma once

#include <vulkan/vulkan.h>

#include <cstdint>
#include <string>
#include <vector>

namespace eh::vk {

struct InputState {
    bool quit = false;
    bool cameraChanged = false;
    bool resetCamera = false;
    bool togglePause = false;
    bool screenshot = false;
    bool resized = false;
    float orbitDX = 0.0f;
    float orbitDY = 0.0f;
    float zoom = 0.0f;
    float exposureDelta = 0.0f;
    uint32_t width = 0;
    uint32_t height = 0;
};

class Window {
public:
    Window() = default;
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    bool init(const std::string& title, uint32_t width, uint32_t height, std::string& error);
    void shutdown();
    std::vector<const char*> vulkanInstanceExtensions() const;
    VkSurfaceKHR createSurface(VkInstance instance, std::string& error) const;
    InputState poll();
    void setTitle(const std::string& title);
    uint32_t width() const { return width_; }
    uint32_t height() const { return height_; }

private:
    void* window_ = nullptr;
    bool dragging_ = false;
    uint32_t width_ = 0;
    uint32_t height_ = 0;
#ifdef EH_WITH_SDL
    void updateDrawableSize();
#endif
};

}  // namespace eh::vk

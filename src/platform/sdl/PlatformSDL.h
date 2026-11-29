#ifndef DOWNWELL_PLATFORM_SDL_H
#define DOWNWELL_PLATFORM_SDL_H

#include "core/Input.h"
#include <SDL.h>
#include <cstdint>
#include <string>

namespace downwell {

// A window that shows a fixed-size ARGB8888 frame, scaled, at 60 updates a second.
class PlatformSDL final {
public:
    PlatformSDL(int width, int height);
    ~PlatformSDL();
    PlatformSDL(const PlatformSDL&) = delete;
    PlatformSDL& operator=(const PlatformSDL&) = delete;

    bool ready() const { return renderer_ != nullptr && framebuffer_ != nullptr; }
    Input pollInput();
    // F12 saves the presented frame to ~/Pictures/Screenshots.
    void present(const std::uint32_t* pixels);
    bool saveScreenshot(const std::uint32_t* pixels, const std::string& path = {});
    void waitForNextTick();

private:
    int width_, height_;
    SDL_Window* window_ = nullptr;
    SDL_GameController* controller_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    SDL_Texture* framebuffer_ = nullptr;
    std::uint64_t nextTick_ = 0;
    bool screenshotRequested_ = false;
};

} // namespace downwell

#endif

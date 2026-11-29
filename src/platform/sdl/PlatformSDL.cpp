#include "PlatformSDL.h"
#include <SDL_image.h>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fcntl.h>
#include <filesystem>
#include <unistd.h>

namespace downwell {

namespace {
constexpr int ticksPerSecond = 60;
}

PlatformSDL::PlatformSDL(int width, int height) : width_(width), height_(height) {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0) {
        std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return;
    }
    window_ = SDL_CreateWindow("Downwell port — gameplay viewer",
                               SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                               width * 2, height * 2, SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    if (!window_) {
        std::fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError());
        return;
    }
    renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!renderer_) renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_SOFTWARE);
    if (!renderer_) {
        std::fprintf(stderr, "SDL_CreateRenderer: %s\n", SDL_GetError());
        return;
    }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    SDL_RenderSetLogicalSize(renderer_, width, height);
    framebuffer_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_ARGB8888,
                                     SDL_TEXTUREACCESS_STREAMING, width, height);
    if (!framebuffer_) std::fprintf(stderr, "SDL framebuffer: %s\n", SDL_GetError());
    nextTick_ = SDL_GetPerformanceCounter();
}

PlatformSDL::~PlatformSDL() {
    if (controller_) SDL_GameControllerClose(controller_);
    if (framebuffer_) SDL_DestroyTexture(framebuffer_);
    if (renderer_) SDL_DestroyRenderer(renderer_);
    if (window_) SDL_DestroyWindow(window_);
    SDL_Quit();
}

Input PlatformSDL::pollInput() {
    Input input;
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_KEYDOWN && !event.key.repeat && event.key.keysym.sym == SDLK_F12)
            screenshotRequested_ = true;
        if (event.type == SDL_QUIT ||
            (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_ESCAPE))
            input.quit = true;
    }
    if (controller_ && !SDL_GameControllerGetAttached(controller_)) {
        SDL_GameControllerClose(controller_);
        controller_ = nullptr;
    }
    if (!controller_)
        for (int index = 0; index < SDL_NumJoysticks(); ++index)
            if (SDL_IsGameController(index) && (controller_ = SDL_GameControllerOpen(index))) break;
    const Uint8* keys = SDL_GetKeyboardState(nullptr);
    const auto button = [&](SDL_GameControllerButton b) {
        return controller_ && SDL_GameControllerGetButton(controller_, b);
    };
    input.left = keys[SDL_SCANCODE_LEFT] || keys[SDL_SCANCODE_A] || button(SDL_CONTROLLER_BUTTON_DPAD_LEFT);
    input.right = keys[SDL_SCANCODE_RIGHT] || keys[SDL_SCANCODE_D] || button(SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
    input.fire = keys[SDL_SCANCODE_SPACE] || keys[SDL_SCANCODE_Z] || button(SDL_CONTROLLER_BUTTON_A);
    input.pause = keys[SDL_SCANCODE_P] || button(SDL_CONTROLLER_BUTTON_START);
    return input;
}

void PlatformSDL::present(const std::uint32_t* pixels) {
    if (screenshotRequested_) {
        screenshotRequested_ = false;
        saveScreenshot(pixels);
    }
    SDL_UpdateTexture(framebuffer_, nullptr, pixels, width_ * int(sizeof *pixels));
    SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
    SDL_RenderClear(renderer_);
    SDL_RenderCopy(renderer_, framebuffer_, nullptr, nullptr);
    SDL_RenderPresent(renderer_);
}

bool PlatformSDL::saveScreenshot(const std::uint32_t* pixels, const std::string& given) {
    namespace fs = std::filesystem;
    fs::path path(given);
    int descriptor = -1;
    std::error_code error;
    if (path.empty()) {
        const char* home = std::getenv("HOME");
        if (!home || !*home) return false;
        const fs::path folder = fs::path(home) / "Pictures" / "Screenshots";
        fs::create_directories(folder, error);
        if (error) return false;
        const std::time_t time = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
        std::tm local{};
        localtime_r(&time, &local);
        char stamp[40];
        std::strftime(stamp, sizeof stamp, "Downwell_%Y-%m-%d_%H-%M-%S", &local);
        // Exclusive creation never overwrites another capture.
        for (unsigned suffix = 0; suffix < 10000; ++suffix) {
            path = folder / (std::string(stamp) + "_" + std::to_string(suffix) + ".png");
            descriptor = ::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0644);
            if (descriptor >= 0 || errno != EEXIST) break;
        }
    } else {
        descriptor = ::open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    }
    if (descriptor < 0) return false;
    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormatFrom(const_cast<std::uint32_t*>(pixels),
        width_, height_, 32, width_ * 4, SDL_PIXELFORMAT_ARGB8888);
    FILE* file = surface ? fdopen(descriptor, "wb") : nullptr;
    bool success = false;
    if (file) {
        SDL_RWops* output = SDL_RWFromFP(file, SDL_TRUE);
        if (output) success = IMG_SavePNG_RW(surface, output, 1) == 0;
        else std::fclose(file);
    } else {
        ::close(descriptor);
    }
    if (surface) SDL_FreeSurface(surface);
    if (!success) fs::remove(path, error);
    SDL_Log(success ? "Screenshot saved: %s" : "Screenshot save failed: %s", path.c_str());
    return success;
}

void PlatformSDL::waitForNextTick() {
    const std::uint64_t frequency = SDL_GetPerformanceFrequency();
    nextTick_ += frequency / ticksPerSecond;
    const std::uint64_t now = SDL_GetPerformanceCounter();
    if (nextTick_ > now) {
        const std::uint64_t milliseconds = (nextTick_ - now) * 1000 / frequency;
        if (milliseconds > 0) SDL_Delay(Uint32(milliseconds));
    } else if (now - nextTick_ > frequency / 4) {
        nextTick_ = now;
    }
}

} // namespace downwell

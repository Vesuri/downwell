#include "platform/sdl/HostGameplay.h"
#include "platform/sdl/PlatformSDL.h"
#include "core/Replay.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <memory>
#include <vector>

// The SDL gameplay viewer. For checks without a person watching,
// DOWNWELL_INPUTS=<path> plays a packed replay tape (one byte per update, as
// the slice routes record it) and DOWNWELL_SCREENSHOT=<frame>:<path> saves that
// update's frame as a PNG and exits.
int main() {
    downwell::PlatformSDL platform(HostGameplay::width, HostGameplay::height);
    if (!platform.ready()) return 1;
    std::unique_ptr<HostGameplay> game(new HostGameplay);
    if (!game->load()) return 20;
    long shotFrame = -1;
    const char* shotPath = nullptr;
    if (const char* shot = std::getenv("DOWNWELL_SCREENSHOT")) {
        char* end = nullptr;
        shotFrame = std::strtol(shot, &end, 10);
        if (end && *end == ':') shotPath = end + 1;
    }
    std::vector<char> tape;
    if (const char* path = std::getenv("DOWNWELL_INPUTS")) {
        std::ifstream in(path, std::ios::binary);
        tape.assign(std::istreambuf_iterator<char>(in), {});
        if (tape.empty()) { std::fprintf(stderr, "missing input tape %s\n", path); return 2; }
    }
    std::vector<std::uint32_t> pixels(HostGameplay::width * HostGameplay::height);
    bool paused = false, pauseHeld = false;
    for (long frame = 0;; ++frame) {
        downwell::Input input = platform.pollInput();
        if (!tape.empty()) {
            const bool quit = input.quit;
            input = std::size_t(frame) < tape.size()
                ? downwell::unpackReplayInput(std::uint8_t(tape[std::size_t(frame)])) : downwell::Input{};
            input.quit = quit;
        }
        if (input.quit) break;
        if (input.pause && !pauseHeld) paused = !paused;
        pauseHeld = input.pause;
        if (!paused && !game->step(input)) { std::fprintf(stderr, "gameplay update failed\n"); return 10; }
        if (!game->render(pixels.data())) { std::fprintf(stderr, "frame render failed\n"); return 10; }
        if (frame == shotFrame && shotPath) return platform.saveScreenshot(pixels.data(), shotPath) ? 0 : 10;
        if (shotPath) continue; // A scripted capture runs unthrottled.
        platform.present(pixels.data());
        platform.waitForNextTick();
    }
    return 0;
}

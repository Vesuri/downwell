#ifndef DOWNWELL_PLATFORM_SDL_HOST_GAMEPLAY_H
#define DOWNWELL_PLATFORM_SDL_HOST_GAMEPLAY_H
#include "core/Input.h"
#include <cstdint>
#include <memory>
#include <vector>

// Gameplay viewer: the shipping GameplayWorld in its world-one configuration
// (no collision owner, as the Amiga game runs it), from the first well. It
// reuses the Amiga build's portable generation, terrain and draw-list code and
// paints each frame with the Amiga renderer's CPU paths, then converts the
// planar frame to RGB. There is no front end: a death or the end of world one
// restarts the run, and the level-clear scene confirms its default choice.
class HostGameplay {
public:
    static constexpr int width = 380, height = 284;
    HostGameplay();
    ~HostGameplay();
    // Reads the generated packs (run from the repository root).
    bool load();
    bool step(const downwell::Input& input);
    // Writes width*height ARGB8888 pixels.
    bool render(std::uint32_t* pixels);
private:
    struct Run;
    bool startRun();
    std::vector<std::uint8_t> rooms_, objects_, patterns_, art_;
    std::unique_ptr<Run> run_;
    downwell::Input previous_{};
    unsigned deadFrames_ = 0;
};
#endif

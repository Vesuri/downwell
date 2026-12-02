#ifndef DOWNWELL_AMIGA_SCENE_ADMISSION_H
#define DOWNWELL_AMIGA_SCENE_ADMISSION_H

#include "AmigaSceneRuntime.h"

// Check ownership at acquisition/dispatch boundaries, never by walking the
// resource or actor catalogue. Explicit pixel/replay fixtures may stage art
// before presentation; ordinary builds must not inherit that exception.
struct AmigaSceneAdmission {
    // W1.16: the garden is a gameplay room (its gun, effects and HUD draw
    // gameplay art); the lease then lasts through style select into the run.
    // W1.33: the splash's last stage uncovers the garden's HUD, so it may
    // lease the garden's art (splashHud: stage 6) ahead of the menu.
    static constexpr bool acquireGameplay(AmigaScene scene, bool referenceOracle, bool splashHud = false) {
        return scene == AmigaScene::gameplay || scene == AmigaScene::menu ||
               (scene == AmigaScene::splash && splashHud) || referenceOracle;
    }
    static constexpr bool stepGameplay(AmigaScene scene, bool cpuArt,
                                      bool dmaArt, bool entryMask,
                                      bool terrainRaster) {
        return scene == AmigaScene::gameplay && cpuArt && dmaArt &&
               entryMask && terrainRaster;
    }
};

#endif

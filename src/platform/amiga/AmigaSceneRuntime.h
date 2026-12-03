#ifndef DOWNWELL_AMIGA_SCENE_RUNTIME_H
#define DOWNWELL_AMIGA_SCENE_RUNTIME_H

#include "core/Input.h"
#include "core/ShopInteraction.h"
#include "core/ResultsDestination.h"
#include "core/FrontEndSounds.h"
#include "core/Binary32Timeline.h"
#include "core/GameMakerRandom.h"
#include "core/SmokeParticle.h"
#include <cstdint>

class GameplayWorld;
namespace downwell { struct CompactGrassRecord; class SoundRequests; }

enum class AmigaScene {
    splash,
    menu,
    styleSelect,
    gameplay
};

class AmigaSceneRuntime {
public:
    AmigaSceneRuntime();
    ~AmigaSceneRuntime();
    AmigaSceneRuntime(const AmigaSceneRuntime&) = delete;
    AmigaSceneRuntime& operator=(const AmigaSceneRuntime&) = delete;
    // W1.16: the garden (rmMenu) runs as a ground room in its own
    // GameplayWorld, created on entering the garden and destroyed on
    // leaving it. create returns a fresh world (construction birth, follow
    // camera, no entry rooms); grass is objGrass's survivors
    // (core/GardenRoom.h), kept by the caller. Without a host the garden
    // player naps forever.
    struct GardenHost {
        void* context = nullptr;
        GameplayWorld* (*create)(void* context) = nullptr;
        void (*destroy)(void* context, GameplayWorld* world) = nullptr;
    };
    void configureGarden(const GardenHost& host, const downwell::CompactGrassRecord* grass, unsigned count) {
        gardenHost_ = host; gardenGrass_ = grass; gardenGrassCount_ = count;
    }
    // The garden world while the garden runs (its sounds, draw state, HUD).
    const GameplayWorld* garden() const { return garden_; }
    GameplayWorld* gardenWorld() { return garden_; } // the host draws and leases art for it
    // W1.45: the garden's ammo HUD changed (count, capacity or jiggle) in a
    // step since the last call.
    bool takeGardenAmmoChanged() { const bool changed = gardenAmmoChanged_; gardenAmmoChanged_ = false; return changed; }
    downwell::SoundRequests* gardenSounds();
    bool gardenGood() const;
    void step(const downwell::Input& input);
    void step(const downwell::Input& input,const downwell::ShopInteraction::Input& edges);
    // Scene-local state only; caller must retire DMA and restore resources,
    // reset the gameplay world and apply the shared RunSession restart.
    bool enterResultsDestination(downwell::ResultsDestination destination);

    AmigaScene scene() const { return scene_; }
    unsigned tick() const { return tick_; }
    int splashStage() const { return splashStage_; }
    unsigned splashDitherFrame() const {
        return (unsigned)(std::uint16_t(splashDitherTenths_) / 10); // 7..113
    }
    bool menuPlayerNapping() const { return menuNapping_; }
    bool menuPlayerVisible() const { return !menuTeleport_; }
    int menuPlayerX() const { return roundedPixel(menuX_); }
    int menuPlayerY() const { return roundedPixel(menuY_); }
    int menuPlayerFacing() const { return menuFacing_; }
    int menuPlayerSprite() const { return menuSprite_; }
    unsigned menuPlayerFrame() const;
    int menuCameraX() const;
    int menuCameraY() const;
    int menuTitleFrame() const { return menuTitleFrame_; }
    // W1.30: objBgNightsky's bgNightsky shows the moon in frames 0 and 1,
    // not in frame 2. Its Create sets image_speed 0, yet on Windows the moon
    // shows two steps in three (seen 1.12.2026), as if the sprite advanced
    // one frame per rmMenu step: after step n it draws frame n mod 3.
    bool menuMoonVisible() const { return menuTicks_ % 3 != 2; }
    // W1.34: rmMenu's ditherFade draws sprDitherFade (frame 0 all black,
    // frame 11 nearly clear) tiled over the playfield until its Animation
    // End; -1 once it is gone.
    int menuDitherFrame() const {
        return menuFadeActive_ ? int(menuFadePosition_ >> downwell::Binary32Timeline::fraction) : -1;
    }
    int menuTitleY() const;
    bool menuTeleportActive() const { return menuTeleport_; }
    bool menuEnterSequenceActive() const { return menuEnterActive_; }
    int menuEnterSequenceY() const { return roundedPixel(menuCameraLockerY_); }
    int styleYOffset() const { return roundedPixel(styleYOffset_); }
    int styleTileY() const { return roundedPixel(styleTileY_); }
    int styleDitherY() const { return roundedPixel(styleDitherY_); }
    int styleSmoothX() const { return roundedPixel(styleSmoothX_); }
    int styleCursor() const { return styleCursor_; }
    bool styleSelected() const { return styleSelected_; }
    // W1.42: the confirmation flash's frame (sprSuperFlash), or -1.
    int styleFlashFrame() const { return styleFlashAge_ < 0 ? -1 : styleFlashAge_ * 7 / 10; }
    // W1.47 hard mode's fxSmoke puffs: x in carousel pixels, y relative to
    // the skull's row, and sprite 84's frame.
    template<class Visit> void visitStyleSmoke(Visit visit) const {
        for (unsigned i = 0; i < styleSmokeCount_; ++i)
            visit(styleSmoke_[i].x, styleSmoke_[i].y, styleSmoke_[i].drawFrame());
    }
    static constexpr unsigned styleSmokeCapacity = 8; // scrSmokefxAngle(.., 6, 2, ..)
    int stylePlayerDescent() const {
        return roundedFinePixel(stylePlayerDescent_);
    }
    int styleVerticalDitherY() const {
        return roundedPixel(styleVerticalDitherY_);
    }
    unsigned styleRunFrame() const { return (styleRunFrame_ >> 8) & 7U; }
    // W1.10 PlayMenu: global.styleUnlock, hardUnlocked, playStyle and
    // hardMode from the save. Style select starts at the saved style.
    void configureStyles(unsigned styleUnlock, bool hardUnlocked, unsigned style, bool hard) {
        styleUnlock_ = styleUnlock > 4 ? 4 : styleUnlock; hardUnlocked_ = hardUnlocked;
        playStyle_ = style > styleUnlock_ ? 0 : style; hardMode_ = hard && hardUnlocked;
    }
    bool styleUnlocked(int style) const { return style >= 0 && unsigned(style) <= styleUnlock_; }
    bool hardUnlocked() const { return hardUnlocked_; }
    bool hardMode() const { return hardMode_; }
    unsigned playStyle() const { return playStyle_; }
    // One-shot: PlayMenu confirmed (ini_write_real style and hardMode).
    bool takeStyleConfirmed() { const bool value = styleConfirmed_; styleConfirmed_ = false; return value; }
    // W2.3: the front end's sound requests (drained by the backend).
    downwell::FrontEndSounds& sounds() { return sounds_; }

private:
    static int roundedPixel(long value);
    static int roundedFinePixel(long value);
    static std::uint32_t addPositiveFloat(std::uint32_t left,
                                          std::uint32_t right);
    static unsigned positiveFloatFloor(std::uint32_t value);
    static std::uint32_t subtractEight(std::uint32_t value);
    static int splashDuration(int stage);
    void enterMenu();
    void enterStyleSelect();
    void stepSplash(bool firePressed);
    void stepMenu(const downwell::Input& input);
    void stepStyleSelect(const downwell::Input& input,
                         bool leftPressed, bool rightPressed,
                         bool firePressed);

    AmigaScene scene_;
    unsigned tick_;
    bool priorLeft_;
    bool priorRight_;
    bool priorFire_;
    int splashStage_;
    int splashTimer_;
    int splashDitherTenths_;

    unsigned menuTicks_;
    // ditherFade: alarm[0] 30, then image_speed 0.2 over its 12 frames.
    int menuFadeAlarm_ = 0;
    std::int32_t menuFadePosition_ = 0, menuFadeRate_ = 0;
    bool menuFadeActive_ = false;
    void advanceMenuFade();
    bool menuNapping_;
    bool menuGrounded_;
    bool menuTeleport_;
    int menuTitleDelay_;
    std::uint32_t menuTitleImage_;
    unsigned menuTitleRevealTicks_;
    int menuTitleReadyTimer_;
    bool menuTitleReady_;
    bool gardenAmmoChanged_ = false;
    bool gardenFresh_ = false; // W1.33: made at splash stage 6, not yet stepped
    bool menuTitleBurstPending_ = false; // W1.35: objTitle's Alarm 0 next Step
    int menuSequenceDelay_;
    bool menuEnterActive_;
    int menuEnterBlackDelay_;
    int menuFacing_;
    int menuSprite_;
    std::uint32_t menuImage_;
    std::uint32_t menuImageSpeed_;
    int menuTitleFrame_;
    long menuX_;
    long menuY_;
    long menuSpeedX_;
    long menuSpeedY_;
    long menuCameraX_;
    long menuCameraY_;
    long menuCameraLockerY_;
    long menuEnterSpeedY_;

    long styleYOffset_;
    long styleTileY_;
    long styleDitherY_;
    long styleRunFrame_;
    long styleSmoothX_;
    int styleCursor_;
    bool styleSelected_;
    int styleFlashAge_ = -1;
    downwell::SmokeParticle styleSmoke_[styleSmokeCapacity];
    unsigned styleSmokeCount_ = 0;
    // Cosmetic only: never the gameplay stream.
    downwell::GameMakerRandom styleRandom_{0x48415244u};
    void stepStyleSmoke();
    void emitStyleSmoke();
    long stylePlayerDescent_;
    long stylePlayerSpeedY_;
    long styleVerticalDitherY_;
    unsigned styleUnlock_ = 0, playStyle_ = 0;
    bool hardUnlocked_ = false, hardMode_ = false, styleConfirmed_ = false;
    bool firstBoot_ = false; // global.firstBoot: the title sting plays once
    downwell::FrontEndSounds sounds_;
    void createGarden();
    void releaseGarden();
    GardenHost gardenHost_{};
    const downwell::CompactGrassRecord* gardenGrass_ = nullptr;
    unsigned gardenGrassCount_ = 0;
    GameplayWorld* garden_ = nullptr;
};

#endif

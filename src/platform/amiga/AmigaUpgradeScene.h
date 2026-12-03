#ifndef DOWNWELL_AMIGA_UPGRADE_SCENE_H
#define DOWNWELL_AMIGA_UPGRADE_SCENE_H
#include "AmigaClearDrawList.h"
#include "AmigaClearSceneAssets.h"
#include "core/Input.h"
#include "AmigaSelectionLayer.h"
#include "AmigaClearBorderColumns.h"
#include "DownwellCopperLists.h"
class GameplayWorld;

// Upgrade-scene lifetime and retained artwork. The application must retire
// DMA before enter(), and drain outstanding blits before refreshArtwork().
// Gameplay rules remain in the shared world/controller.
class AmigaUpgradeScene {
    unsigned offerCount_ = 0, offers_[4] = {};
    unsigned char owned_[23] = {};
    bool left_ = false, right_ = false, heartGoal_ = false;
    const UBYTE* sourceArt_ = nullptr;
    unsigned sourceArtBytes_ = 0, area_ = 0, level_ = 0;
    AmigaClearBorderColumns columns_;
    AmigaSelectionLayer layers_[2];
    AmigaClearDrawList drawList_;
    DownwellStyleCopperList lists_[2] = {{nullptr, 0, AmigaSelectionLayer::planeBytes},
                                         {nullptr, 0, AmigaSelectionLayer::planeBytes}};
    bool displayReady_[2] = {};
    // W1.48 scrResult's level-up flash: a parentNoloopFx of sprFxLevelUp at
    // image speed 0.5, at the player's position when the upgrade is taken.
    int flashAge_ = -1, flashY_ = 0, flashSlotFrame_ = -1;
    UBYTE* bank_ = nullptr;
public:
    AmigaUpgradeScene() = default;
    AmigaUpgradeScene(const AmigaUpgradeScene&) = delete;
    AmigaUpgradeScene& operator=(const AmigaUpgradeScene&) = delete;
    // Borrow the alternating Chip programs only after previous DMA users
    // have retired. Binding does not write their contents or publish a list.
    void bindDisplay(UWORD* first, UWORD* second, unsigned capacity) {
        for (unsigned i = 0; i < 2; ++i) {
            lists_[i] = DownwellStyleCopperList(i ? second : first, capacity, AmigaSelectionLayer::planeBytes);
            // W1.44: PF2 (the HUD) over everything, PF1 (Result's texts)
            // over every sprite: the player (channels 0-3) over the walls.
            lists_[i].setPriority(0x0040);
        }
        invalidateDisplay();
    }
    void invalidateDisplay() { displayReady_[0] = displayReady_[1] = false; }
    AmigaClearSceneAssets assets;
    bool presented = false;
    bool enter(GameplayWorld& world, unsigned style, const downwell::Input& input,
        UBYTE* storage, unsigned storageBytes, unsigned hudBytes,
        const UBYTE* art, unsigned artBytes, const UBYTE* mask, unsigned maskBytes);
    bool step(GameplayWorld& world, const downwell::Input& input);
    bool needsArtwork(const GameplayWorld& world) const;
    bool refreshArtwork(const GameplayWorld& world, UBYTE* storage,
        const UBYTE* art, unsigned artBytes);
    // The player's hardware sprite parts take channels 0-3; the walls 4-7.
    static constexpr unsigned playerChannels = 8 - AmigaClearBorderColumns::channels;
    struct Frame {
        const UBYTE* layer = nullptr;
        int playerX = 0, playerY = 0;
        const UWORD* walls[AmigaClearBorderColumns::channels] = {};
        const UBYTE* wallRows = nullptr; // the walls' canvas at the shown row (verification)
    };
    // player: playerChannels sprite pointers (null for an unused channel).
    bool updateDisplay(unsigned back, const Frame& frame, const UBYTE* mask,
        const UWORD* const* player, const Sprite& nullSprite, const Palette& palette, const UBYTE* hud) {
        if (back >= 2 || !lists_[back].data() || !frame.layer) return false;
        const UWORD* sprites[8];
        for (unsigned i = 0; i < 8; ++i)
            sprites[i] = i < playerChannels ? player[i] : frame.walls[i - playerChannels];
        displayReady_[back] = displayReady_[back]
            ? lists_[back].update(frame.layer, mask, sprites)
            : lists_[back].build(frame.layer, mask, nullSprite, palette, hud, sprites);
        return displayReady_[back];
    }
    const DownwellStyleCopperList& copper(unsigned back) const { return lists_[back]; }
    // columns: AmigaClearBorderColumns::bytes of Chip RAM for the walls.
    bool render(unsigned back, UBYTE* columns, UBYTE* layer, const UBYTE* pack,
        const UBYTE* end, const GameplayWorld& world, Frame& frame);
    // W1.48 for the verifier: the flash's frame (-1: none) and world y.
    int flashFrame() const { return flashAge_ < 0 ? -1 : flashAge_ / 2; }
    int flashY() const { return flashY_; }
};
#endif

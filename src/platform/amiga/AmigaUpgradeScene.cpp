#include "AmigaUpgradeScene.h"
#include "core/GameplayWorld.h"
#include "AmigaMenuScroll.h"
#include "core/Profile.h"

bool AmigaUpgradeScene::enter(GameplayWorld& world, unsigned style,
    const downwell::Input& input, UBYTE* storage, unsigned storageBytes,
    unsigned hudBytes, const UBYTE* art, unsigned artBytes,
    const UBYTE* mask, unsigned maskBytes) {
    invalidateDisplay();
    if (!world.enterLevelClear(style, heartGoal_) ||
        !assets.prepare(storage, storageBytes, hudBytes, art, artBytes,
            mask, maskBytes, nullptr, 0, world.runStage().area, world.runStage().level))
        return false;
    offerCount_ = 0;
    flashAge_ = flashSlotFrame_ = -1; bank_ = storage + assets.layout.resultsOffset;
    sourceArt_ = art; sourceArtBytes_ = artBytes;
    area_ = world.runStage().area; level_ = world.runStage().level;
    columns_.invalidate();
    for (auto& layer : layers_) layer.invalidate();
    left_ = input.left; right_ = input.right;
    for (unsigned i = 0; i < 23; ++i) owned_[i] = world.upgrades().levels[i];
    presented = true;
    return true;
}

bool AmigaUpgradeScene::step(GameplayWorld& world, const downwell::Input& input) {
    bool confirm = input.fire;
    // Twelve frames at 0.5: the instance ends after its 24th step.
    if (flashAge_ >= 0 && (++flashAge_) * 5 >= 120) flashAge_ = -1;
    bool flash = false;
    if (!world.stepLevelClear(confirm, input.left && !left_, input.right && !right_,
        heartGoal_, [&](downwell::LevelClearSelection::Effect effect, unsigned) {
            flash |= effect == downwell::LevelClearSelection::Effect::confirmationEffect;
        })) return false;
    if (flash) {
        flashAge_ = 0;
        flashY_ = downwell::LevelClearRaster::floorBinary32(
            downwell::LevelClearCoordinate{world.levelClear().motion.playerY, false});
    }
    left_ = input.left; right_ = input.right;
    return true;
}

bool AmigaUpgradeScene::needsArtwork(const GameplayWorld& world) const {
    const auto& room = world.levelClear();
    const unsigned count = world.levelClearFrame().choices ? room.selection.lastIndex + 1 : 0;
    if (count != offerCount_) return true;
    for (unsigned i = 0; i < count; ++i) if (offers_[i] != room.offers.ids[i]) return true;
    for (unsigned i = 0; i < 23; ++i) if (owned_[i] != world.upgrades().levels[i]) return true;
    return false;
}

bool AmigaUpgradeScene::refreshArtwork(const GameplayWorld& world, UBYTE* storage,
    const UBYTE* art, unsigned artBytes) {
    // Offer changes only reselect records from this immutable source. A new
    // stage/source must enter a new scene instead of preserving old pixels.
    if (art != sourceArt_ || artBytes != sourceArtBytes_ ||
        world.runStage().area != area_ || world.runStage().level != level_) return false;
    const auto& room = world.levelClear();
    const unsigned count = world.levelClearFrame().choices ? room.selection.lastIndex + 1 : 0;
    if (!assets.changeOffers(storage, art, artBytes, room.offers.ids, count,
        world.runStage().area, world.runStage().level, world.upgrades().levels)) return false;
    offerCount_ = count; flashSlotFrame_ = -1; bank_ = storage + assets.layout.resultsOffset;
    for (unsigned i = 0; i < count; ++i) offers_[i] = room.offers.ids[i];
    for (unsigned i = 0; i < 23; ++i) owned_[i] = world.upgrades().levels[i];
    const UBYTE* bank = storage + assets.layout.resultsOffset;
    // AmigaClearBank always copies the same border tiles/strips for this
    // area, independent of offers and inventory. Keep their pixels.
    columns_.rebindEquivalentArtwork(bank, bank + assets.bankBytes);
    for (auto& layer : layers_) layer.invalidate();
    return true;
}

bool AmigaUpgradeScene::render(unsigned back, UBYTE* columns, UBYTE* layer,
    const UBYTE* pack, const UBYTE* end, const GameplayWorld& world, Frame& frame) {
    if (back >= 2) return false;
    const auto& room=world.levelClear(); const auto& snapshot=world.levelClearFrame();
    const int top=room.motion.viewY(), borderTop=top-snapshot.tileY;
    if (top<0 || borderTop<0 || top>324 || borderTop>324) return false;
    { DW_PROFILE_SCOPE(profileClearDrawList);
      if (!drawList_.build(room,snapshot,world.upgrades(),true,true)) return false;
      for(unsigned i=0;i<drawList_.count;++i) {
          drawList_.commands[i].x-=110;
          drawList_.commands[i].y+=top;
      }
      if (flashAge_ >= 0) {
          // Depth -50500: over all of Result's draws (the player sprite
          // stays in front of it). Frame 11 is blank.
          const int flashFrame = flashAge_ / 2;
          if (flashFrame != flashSlotFrame_) {
              if (!bank_ || pack != bank_ || !AmigaClearBank::setFlash(bank_, unsigned(end - pack),
                      sourceArt_, sourceArtBytes_, unsigned(flashFrame))) return false;
              flashSlotFrame_ = flashFrame;
          }
          if (drawList_.count == AmigaClearOverlay::capacity) return false;
          drawList_.commands[drawList_.count++] = {AmigaClearBank::flashId, unsigned(flashFrame), 80, flashY_, 1};
      }
    }
    unsigned pixels=0;
    { DW_PROFILE_SCOPE(profileClearBorder);
      if (!columns_.bind(columns) || !columns_.render(pack,end,snapshot) ||
          !columns_.compose(back,unsigned(borderTop))) return false; }
    { DW_PROFILE_SCOPE(profileClearOverlay);
      if (!layers_[back].render(layer,pack,end,drawList_.commands,drawList_.count,pixels)) return false; }
    // W1.44: gameplay's display, so the Sprite API's landscape logical x is
    // the draw list's (the well's x 0 is logical x 110).
    frame={layers_[back].view(unsigned(top)),drawList_.playerX,drawList_.playerY,{},columns_.canvas(unsigned(borderTop))};
    for (unsigned i = 0; i < AmigaClearBorderColumns::channels; ++i) frame.walls[i] = columns_.sprite(back, i);
    return frame.layer != nullptr;
}

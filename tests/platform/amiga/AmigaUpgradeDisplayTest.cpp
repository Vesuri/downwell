#include "platform/amiga/AmigaUpgradeScene.h"
#include <cassert>
#include <cstdio>

class Sprite {};
class Palette {};
static unsigned builds, updates;
static bool buildOK = true, updateOK = true;
static const UBYTE *layerSeen, *maskSeen, *hudSeen;
static const UWORD* spritesSeen[8];
static UWORD prioritySeen;
CopperList::CopperList(UWORD* words, unsigned capacity)
    : words_(words), capacity_(capacity), count_(0), valid_(words != nullptr) {}
DownwellStyleCopperList::DownwellStyleCopperList(UWORD* words, unsigned capacity, unsigned planeBytes)
    : CopperList(words, capacity), frame0Offset_(0), frame1Offset_(0), maskOffset_(0), modeOffset_(0),
      framePlaneBytes_(planeBytes) {}
bool DownwellStyleCopperList::build(const UBYTE* frame, const UBYTE* mask, const Sprite&, const Palette&,
    const UBYTE* hud, const UWORD* const* sprites) {
    ++builds; layerSeen=frame; maskSeen=mask; hudSeen=hud; prioritySeen=bplcon2_;
    for (unsigned i=0;i<8;++i) spritesSeen[i]=sprites[i];
    return buildOK;
}
bool DownwellStyleCopperList::update(const UBYTE* frame, const UBYTE* mask, const UWORD* const* sprites) {
    ++updates; layerSeen=frame; maskSeen=mask;
    for (unsigned i=0;i<8;++i) spritesSeen[i]=sprites[i];
    return updateOK;
}
int main() {
    AmigaUpgradeScene scene;
    UWORD words[2][400]{};
    UBYTE layer[608]{}, mask[608]{}, hud[16]{};
    UWORD player[AmigaUpgradeScene::playerChannels][4]{}, walls[AmigaClearBorderColumns::channels][4]{};
    const UWORD* players[AmigaUpgradeScene::playerChannels];
    for (unsigned i=0;i<AmigaUpgradeScene::playerChannels;++i) players[i]=player[i];
    Sprite null;
    Palette palette;
    AmigaUpgradeScene::Frame frame;
    frame.layer=layer;
    for (unsigned i=0;i<AmigaClearBorderColumns::channels;++i) frame.walls[i]=walls[i];
    auto draw=[&](unsigned slot, const UBYTE* cover) {
        return scene.updateDisplay(slot,frame,cover,players,null,palette,hud);
    };
    assert(!draw(0,nullptr) && !draw(2,nullptr) && builds==0 && updates==0);
    scene.bindDisplay(words[0],words[1],400);
    for (unsigned entry=0;entry<2;++entry) {
        scene.invalidateDisplay();
        for (unsigned tick=0;tick<300;++tick) {
            frame.layer=layer+tick;
            const UBYTE* cover=tick<100 ? mask+tick : nullptr;
            assert(draw(tick%2,cover));
            assert(layerSeen==frame.layer && maskSeen==cover);
            // W1.44: the player's channels, then the four wall columns.
            for (unsigned i=0;i<8;++i)
                assert(spritesSeen[i]==(i<AmigaUpgradeScene::playerChannels ? player[i] :
                    walls[i-AmigaUpgradeScene::playerChannels]));
            assert(scene.copper(tick%2).data()==words[tick%2]);
        }
    }
    // PF2 is gameplay's HUD; PF1 (Result's texts) is over every sprite.
    assert(builds==4 && updates==596 && hudSeen==hud && prioritySeen==0x0040);
    updateOK=false;
    assert(!draw(0,mask));
    updateOK=true; buildOK=false;
    assert(!draw(0,mask));
    buildOK=true;
    const unsigned before=builds;
    assert(draw(0,mask) && builds==before+1);
    frame.layer=nullptr;
    assert(!draw(1,nullptr));
    frame.layer=layer;
    scene.bindDisplay(nullptr,words[0],400);
    assert(!draw(0,nullptr) && draw(1,nullptr));
    assert(scene.copper(1).data()==words[0]);
    std::puts("Upgrade display: two entries, 600 frames, HUD, wall sprites, mask retirement and failure recovery passed");
}

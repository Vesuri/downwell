#include "AmigaGardenScene.h"
#include "AmigaSceneRuntime.h"
#include "AmigaMenuCache.h"
#include "AmigaProfile.h"
#include "AmigaMenu.h"

bool AmigaGardenScene::prepare(const AmigaMenuDrawList& list,const UBYTE* pack,const UBYTE* end) {
    ready_=false; title_=-1; grassCount_=0;
    for(unsigned i=0;i<list.count;++i) {
        if(list.items[i].objectId!=313) continue;
        if(grassCount_==downwell::CompactScenery::grassCapacity) return false;
        grass_[grassCount_++]={list.items[i].x,list.items[i].y};
    }
    if(!foreground_ || !background_ || !entry_ || !pack || !end ||
        !amigaRenderMenuCache(list,pack,end,foreground_,background_,entry_)) return false;
    pack_=pack; end_=end; ready_=true;
    return true;
}

bool AmigaGardenScene::updateTitle(const AmigaSceneRuntime& scenes) {
    if(!ready_) return false;
    DW_PROFILE_PHASE(profileTitle);
    if(title_!=scenes.menuTitleFrame()) {
        if(!amigaRenderMenuTitle(UWORD(scenes.menuTitleFrame()),pack_,end_,foreground_,entry_)) return false;
        title_=scenes.menuTitleFrame();
    }
    return true;
}

bool AmigaGardenScene::drawGrass(Bitmap& plane, const downwell::CompactScenery& scenery,
                                 const AmigaGardenView& view) const {
    using C = AmigaGardenComposite;
    if(!ready_) return false;
    const int left = C::apertureX - view.foregroundX - (view.entry ? C::entryWorldX : 0);
    const int top = -view.foregroundRow - (view.entry ? 0 : C::cacheWorldY);
    for(unsigned i=0;i<grassCount_;++i) {
        for(unsigned j=0;j<scenery.grassEnd;++j) {
            const auto& r=scenery.grass[j];
            if(!r.live || r.x!=grass_[i].x || r.y!=grass_[i].y) continue;
            if(!amigaDrawMenuSprite(plane,pack_,end_,UWORD(r.drawSprite()),UWORD(r.frame()),
                                    left+r.x,top+r.y)) return false;
            break;
        }
    }
    return true;
}

#include "platform/amiga/AmigaGardenScene.h"
#include "GardenTestHost.h"
#include "platform/amiga/AmigaSceneRuntime.h"
#include "platform/amiga/AmigaMenu.h"
#include "platform/amiga/AmigaMenuScroll.h"
#include <cassert>
#include <cstdio>

// Ownership doubles; the native startup gate checks the real caches.
static unsigned preparations, titles;
static bool prepareOK=true, titleOK=true;
bool amigaRenderMenuCache(const AmigaMenuDrawList&,const UBYTE*,const UBYTE*,
    UBYTE*,UBYTE*,UBYTE*) { ++preparations; return prepareOK; }
bool amigaRenderMenuTitle(UWORD,const UBYTE*,const UBYTE*,UBYTE*,UBYTE*) {
    ++titles; return titleOK;
}
class Bitmap { public: int id; };
struct GrassDraw { UWORD sprite, frame; int x, y; };
static GrassDraw draws[8];
static unsigned drawCount;
bool amigaDrawMenuSprite(Bitmap&,const UBYTE*,const UBYTE*,UWORD sprite,UWORD frame,int x,int y) {
    if(drawCount<8) draws[drawCount]={sprite,frame,x,y};
    ++drawCount; return true;
}
static void grass() {
    // W1.16: the world's grass draws in draw-list order at the composite's
    // mapping, swaying or laid; removed instances draw nothing.
    UBYTE foreground[8]{}, background[8]{}, entry[8]{}, art[20]{};
    static AmigaMenuDrawList list{};
    list.count=0;
    auto add=[&](int object,int x,int y){ list.items[list.count++]={list.count,x,y,object,0,0,0}; };
    add(300,10,10); add(313,200,420); add(313,180,430); add(313,250,425);
    AmigaGardenScene scene(foreground,background,entry);
    Bitmap plane{};
    downwell::CompactScenery scenery{};
    assert(!scene.drawGrass(plane,scenery,AmigaGardenComposite::view(150,300,false)));
    assert(scene.prepare(list,art,art+20) && scene.grassCount()==3);
    auto& laid=scenery.grass[scenery.grassEnd++];
    laid.live=true; laid.x=180; laid.y=430; laid.sprite=636; laid.active=false;
    auto& sway=scenery.grass[scenery.grassEnd++];
    sway.live=true; sway.x=200; sway.y=420; sway.sprite=637; sway.phase16=2<<16;
    auto& gone=scenery.grass[scenery.grassEnd++];
    gone.live=false; gone.x=250; gone.y=425;
    const auto view=AmigaGardenComposite::view(150,300,false); // cache x 150, row 16
    drawCount=0;
    assert(scene.drawGrass(plane,scenery,view) && drawCount==2);
    assert(draws[0].sprite==637 && draws[0].frame==2 && draws[0].x==110-150+200 && draws[0].y==420-284-16);
    assert(draws[1].sprite==634 && draws[1].frame==0 && draws[1].x==110-150+180 && draws[1].y==430-284-16);
    const auto entryView=AmigaGardenComposite::view(250,400,true); // entry x 10, row 400
    drawCount=0;
    assert(scene.drawGrass(plane,scenery,entryView) && drawCount==2);
    assert(draws[0].x==110-10-240+200 && draws[0].y==420-400);
    // More grass than the world holds is refused.
    list.count=0;
    for(unsigned i=0;i<=downwell::CompactScenery::grassCapacity;++i) add(313,int(i),0);
    assert(!scene.prepare(list,art,art+20));
}
static void moon() {
    // W1.30: the moon shows after rmMenu steps 0 and 1 of every three and is
    // cleared after step 2; its box's neighbouring bits stay as prepared.
    static UBYTE sky[amigaMenuCacheBytesPerRow*amigaMenuCacheHeight];
    UBYTE foreground[8]{}, entry[8]{}, art[20]{};
    AmigaMenuDrawList list{};
    AmigaSceneRuntime runtime;
    configureTestGarden(runtime);
    assert(runtime.enterResultsDestination(downwell::ResultsDestination::surface));
    AmigaGardenScene scene(foreground,sky,entry);
    for(auto& b:sky) b=0xff;
    assert(!scene.moonChanges(runtime));
    assert(scene.prepare(list,art,art+20));
    UBYTE* row=sky+53*amigaMenuCacheBytesPerRow+15;
    const UBYTE hidden[5]={0xfc,0,0,0,0x0f};
    unsigned hides=0, shows=0;
    for(unsigned step=1;step<=9;++step) {
        runtime.step(downwell::Input{});
        const bool shown=runtime.menuMoonVisible();
        assert(shown==(step%3!=2));
        const bool changes=scene.moonChanges(runtime);
        scene.updateMoon(runtime);
        assert(!scene.moonChanges(runtime));
        if(changes) (shown?shows:hides)++;
        for(unsigned y=0;y<30;++y) for(unsigned i=0;i<5;++i)
            assert(row[y*amigaMenuCacheBytesPerRow+i]==(shown?0xff:hidden[i]));
        assert(row[-1]==0xff && row[5]==0xff && row[-int(amigaMenuCacheBytesPerRow)]==0xff &&
               row[30*amigaMenuCacheBytesPerRow]==0xff);
    }
    assert(hides==3 && shows==3);
}
int main() {
    UBYTE foreground[8]{}, background[8]{}, entry[8]{}, art[20]{};
    AmigaMenuDrawList list{};
    AmigaSceneRuntime runtime;
    configureTestGarden(runtime);
    assert(runtime.enterResultsDestination(downwell::ResultsDestination::surface));
    AmigaGardenScene scene(foreground,background,entry);
    assert(!scene.updateTitle(runtime));
    assert(!scene.prepare(list,nullptr,art+20));
    assert(preparations==0);
    assert(scene.prepare(list,art,art+20));
    for(unsigned i=0;i<240;++i) assert(scene.updateTitle(runtime));
    assert(preparations==1 && titles==1); // the title draws only when it changes
    assert(scene.prepare(list,art,art+20));
    titleOK=false;
    assert(!scene.updateTitle(runtime));
    titleOK=true;
    assert(scene.updateTitle(runtime) && titles==3);
    prepareOK=false;
    assert(!scene.prepare(list,art,art+20));
    assert(!scene.updateTitle(runtime));
    prepareOK=true;
    assert(scene.prepare(list,art,art+20));
    assert(scene.updateTitle(runtime));
    grass();
    moon();
    std::puts("Garden scene retains artwork and redraws the title only when it changes; grass draws in room order; "
              "the moon shows two steps in three");
}

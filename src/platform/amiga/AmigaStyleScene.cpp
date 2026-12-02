#include "AmigaStyleScene.h"
#include "AmigaSceneRuntime.h"
#include "AmigaProfile.h"
#include "framework/AmigaHardware.h"
#include "framework/Sprite.h"
#include "AmigaMenuScroll.h"
#include "AmigaRenderer.h"

bool AmigaStyleScene::bindIcons(){
    const auto word=[](const UBYTE* p){return unsigned(p[0])*256+p[1];};
    const auto dword=[&](const UBYTE* p){return word(p)*65536u+word(p+2);};
    if(end_-pack_<20||word(pack_+4)!=2||word(pack_+6)!=20)return false;
    const unsigned count=dword(pack_+8);
    if(count>unsigned(end_-pack_-20)/24)return false;
    for(unsigned i=0;i<iconCount;++i){
        const unsigned style=i/8;
        const unsigned id=i<lockedIcon?(style==0?65510:65513+style):
            i<rightIcon?65511:i==rightIcon?65512:65513;
        const unsigned variant=i<lockedIcon?i%8:i<rightIcon?i-lockedIcon:0;
        unsigned lo=0,hi=count;const UBYTE* r=nullptr;
        while(lo<hi){const unsigned mid=lo+(hi-lo)/2;const auto* p=pack_+20+mid*24;
            const unsigned key=dword(p),wanted=id*65536u+variant;
            if(key<wanted)lo=mid+1;else if(key>wanted)hi=mid;else{r=p;break;}}
        if(!r||word(r+14)!=4||word(r+8)!=16||word(r+10)>32||dword(r+20)!=272)return false;
        const unsigned offset=dword(r+16);
        if(offset>unsigned(end_-pack_)||272>unsigned(end_-pack_)-offset)return false;
        auto& icon=icons_[i];icon.x=short(word(r+4));icon.y=short(word(r+6));icon.height=word(r+10);
        icon.data[0]=(UWORD*)(pack_+offset);icon.data[1]=(UWORD*)(pack_+offset+136);
    }
    return true;
}

bool AmigaStyleScene::prepareIcons(unsigned slot,int top,Frame& frame){
    unsigned indices[8],commands[8],used=0,locks=0;
    // Certify the whole moving layer before changing either commands or DMA
    // headers. A partially vertically clipped sprite retains the planar path.
    for(unsigned i=0;i<drawList_.count;++i){const auto& c=drawList_.commands[i];
        if(c.id<65500||c.id>65507)continue;
        const bool run=c.id==65500||c.id>=65504;
        if(run&&c.frame>=8)return false;
        const unsigned index=run?(c.id==65500?0:c.id-65503)*8+c.frame:
            c.id==65501?lockedIcon+locks++:c.id==65502?rightIcon:leftIcon;
        if(index>=iconCount||used==8||locks>4)return false;
        const auto& icon=icons_[index];const int y=c.y-top-icon.y;
        if(y<0&&y+icon.height>0)return false;
        if(y<284&&y+icon.height>284)return false;
        if(y+icon.height<=0||y>=284)continue;
        indices[used]=index;commands[used++]=i;
    }
    for(unsigned i=0;i<used;++i){const auto& c=drawList_.commands[commands[i]];const auto& icon=icons_[indices[i]];
        Sprite sprite(icon.data[slot],UWORD(icon.height));
        sprite.setX(UWORD(downwellDisplayHStart+downwellPlayfieldX+c.x-icon.x));
        sprite.setY(UWORD(downwellDisplayVStart+c.y-top-icon.y));
        frame.sprites[used-1-i]=icon.data[slot];
    }
    unsigned out=0;
    for(unsigned i=0;i<drawList_.count;++i){const auto& c=drawList_.commands[i];
        if(c.id>=65500&&c.id<=65507)continue;
        drawList_.commands[out++]=c;
    }
    drawList_.count=out;frame.hardware=true;return true;
}

AmigaStyleScene::AmigaStyleScene(UBYTE* cache, unsigned cacheBytes,
    UWORD* firstList, UWORD* secondList, unsigned listWords,
    UBYTE* firstFrame, UBYTE* secondFrame, unsigned frameBytes)
    : cache_(cache), cacheBytes_(cacheBytes),
      targets_{firstFrame,secondFrame},frameBytes_(frameBytes),
      lists_{DownwellStyleCopperList(firstList,listWords,AmigaSelectionLayer::planeBytes),
             DownwellStyleCopperList(secondList,listWords,AmigaSelectionLayer::planeBytes)} {}

void AmigaStyleScene::setSecondTarget(UBYTE* second) {
    if (targets_[1] == second) return;
    targets_[1] = second;
    layers_[1].invalidate();
    built_[1] = false;
}

bool AmigaStyleScene::beginPrepare(const UBYTE* pack,const UBYTE* end) {
    prepared_ = preparing_ = false;
    layers_[0].invalidate(); layers_[1].invalidate();
    built_[0] = built_[1] = false;
    // The frames are bound by render(): the second is style select's own.
    if (!cache_ || cacheBytes_ < amigaStyleCacheBytes || !pack || !end ||
        frameBytes_<AmigaSelectionLayer::bytes) return false;
    pack_ = pack; end_ = end; preparation_ = {}; preparing_ = true;
#ifndef DOWNWELL_REFERENCE_STYLE_SPRITES
    if(!bindIcons()){preparing_=false;return false;}
#endif
    return true;
}

bool AmigaStyleScene::preparePart(){
    if(prepared_)return true;
    if(!preparing_)return false;
    if(!amigaBuildStyleBorderPart(pack_,end_,cache_+amigaStyleFrameBytes*2,preparation_)){
        preparing_=false;return false;
    }
    if(preparation_.complete()){preparing_=false;prepared_=true;}
    return true;
}

bool AmigaStyleScene::prepare(const UBYTE* pack,const UBYTE* end,bool borderPreserved){
    if(!borderPreserved||(!prepared_&&!preparing_)||pack_!=pack||end_!=end){
        if(!beginPrepare(pack,end))return false;
    }else{
        layers_[0].invalidate();layers_[1].invalidate();
        built_[0]=built_[1]=false;
    }
    while(preparing_)if(!preparePart())return false;
    return prepared_;
}

bool AmigaStyleScene::render(unsigned slot, const AmigaSceneRuntime& scenes,
    Frame& frame) {
    frame = {};
    if (!prepared_ || slot >= 2 || !targets_[slot] || targets_[0] == targets_[1]) return false;
    const int top=AmigaStyleDrawList::baseView-scenes.styleYOffset();
    if(top<0 || top>int(AmigaSelectionLayer::height-284) || !drawList_.build(scenes)) return false;
    const auto* border = cache_ + amigaStyleFrameBytes*2;
    const UBYTE* const mask = scenes.styleDitherY() < 684 || scenes.styleSelected()
        ? amigaStyleMask(cache_,scenes) : nullptr;
    DW_PROFILE_PHASE(profileStyleActors);
#ifndef DOWNWELL_REFERENCE_STYLE_SPRITES
    // W1.39: the sprites are above PF1, so while the reveal mask (PF1's
    // BPL5) is up the carousel stays planar, under it.
    if(!mask)prepareIcons(slot,top,frame);
#endif
    unsigned painted=0;
    if (!layers_[slot].render(targets_[slot],pack_,end_,drawList_.commands,drawList_.count,painted)) { frame = {}; return false; }
    frame.paintedPixels = painted;
    frame.content = layers_[slot].view(unsigned(top));
    frame.border = border - scenes.styleTileY()*amigaStyleBytesPerRow;
    frame.mask = mask;
    if (!frame.content) { frame = {}; return false; }
    // W1.39: PF2 is the HUD, so the walls (the border's words 0 and 9:
    // sprite 51 at x 0 and 160) are copied into PF1's own columns, which
    // the content does not draw.
    for (unsigned plane = 0; plane < 2; ++plane)
        for (unsigned word = 0; word < 2; ++word) {
            const unsigned at = word ? 18 : 0;
            AmigaHardware::blitterGeneral({
                reinterpret_cast<const UWORD*>(frame.border + plane * amigaStyleBorderPlaneBytes + at), nullptr, nullptr,
                reinterpret_cast<UWORD*>(const_cast<UBYTE*>(frame.content) + plane * AmigaSelectionLayer::planeBytes + at),
                WORD(amigaStyleBytesPerRow - 2), 0, 0, WORD(AmigaSelectionLayer::stride - 2),
                0x09f0, 0, 0xffff, 0xffff, UWORD(amigaStyleHeight << 6 | 1)});
        }
    DW_PROFILE_PHASE(profileStyleDrain);
    AmigaHardware::blitterDrain();
    return true;
}

bool AmigaStyleScene::updateCopper(unsigned slot, const Frame& frame,
    const Sprite& nullSprite, const Palette& palette) {
    if (!prepared_ || slot >= 2 || !frame.content || !hud_) return false;
    const auto* sprites=frame.hardware?frame.sprites:nullptr;
    if (!(built_[slot] ? lists_[slot].update(frame.content,frame.mask,sprites)
          : lists_[slot].build(frame.content,frame.mask,nullSprite,palette,hud_,sprites))) return false;
    built_[slot] = true;
    return true;
}

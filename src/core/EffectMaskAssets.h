#ifndef DOWNWELL_CORE_EFFECT_MASK_ASSETS_H
#define DOWNWELL_CORE_EFFECT_MASK_ASSETS_H
#include "BinaryEffectSurface.h"
#include "EntryDitherMask.h"
#include "CorpseSprites.h"
#include <cstddef>
#include <cstdint>
#include "DwapPack.h"

namespace downwell {
// Borrowed immutable views of existing offline DWAP color planes and masks. No allocation,
// texture decoding, pixel conversion or target-specific types. The pack must
// remain alive and unchanged until these descriptors are discarded.
class EffectMaskAssets {
public:
    struct Asset {
        BinaryEffectSurface<>::Mask mask{};
        int originX=0,originY=0;
        const std::uint8_t* low=nullptr;
        const std::uint8_t* high=nullptr;
    };
    // The controller-surface art other than the explosion pages, sorted by
    // sprite: resolved once at bind (W3.28) and, in the same order, the
    // Amiga stamp bank's combined streams (tools/generate-effect-stamps.py).
    struct SurfaceGroup{std::uint16_t sprite;std::uint8_t frames,first;};
    static constexpr unsigned surfaceGroups=30,surfaceImages=82;
    static constexpr SurfaceGroup surfaceGroup[surfaceGroups]={
        {21,3,0},{22,3,3},{23,3,6},{84,9,9},{91,6,18},{102,12,24},{115,4,36},{116,4,40},{131,2,44},
        {133,4,46},{134,4,50},{158,1,54},{165,1,55},{172,1,56},{179,1,57},{206,1,58},{281,1,59},
        {291,1,60},{337,1,61},{526,4,62},{700,4,66},{701,4,70},{62158,1,74},{62165,1,75},{62172,1,76},
        {62179,1,77},{62206,1,78},{62281,1,79},{62291,1,80},{62337,1,81}};
    // Image `index` in surfaceGroup order, or null where the pack lacks it.
    const Asset* surfaceImage(unsigned index)const{
        return ready_&&index<surfaceImages&&surface_[index].low?&surface_[index]:nullptr;
    }
    bool ready()const{return ready_;}
    void release(){ready_=false;pack_=nullptr;size_=count_=0;entryMask_=nullptr;}
    bool bindEntryMask(const std::uint8_t* data,std::size_t bytes){
        entryMask_=nullptr;
        if(!data||bytes!=EntryDitherMask::bytes)return false;
        entryMask_=data;return true;
    }
    // This compact bank represents the centered, unit-scale source sprite.
    // Unsupported placement fails rather than silently clipping different art.
    bool entryDither(int screenX,int screenY,Asset& out)const{
        unsigned offset;
        if(!entryMask_||screenX!=80||!EntryDitherMask::offset(screenY,offset))return false;
        const auto* mask=entryMask_+offset;
        // Pen 3 is opaque black. Alias both color planes to alpha: no zero
        // bitmap allocation, conversion, or copy is needed on the host.
        out={{mask,284*48,384,284,48},110,0,mask,mask};return true;
    }
    const Asset* smoke(unsigned frame)const{return ready_ && frame<9 ? &surface_[9+frame] : nullptr;}
    const Asset* shade()const{return ready_ ? &shade_ : nullptr;}
    const Asset* currency(bool large,unsigned frame)const{
        return ready_ && frame<4 ? &surface_[(large?50:46)+frame] : nullptr;
    }
    // Optional offline debris frames. Old packs remain usable for smoke/gems;
    // a missing frame fails without exposing a partial descriptor.
    bool debris(unsigned sprite,unsigned frame,Asset& out)const{
        const unsigned frames=sprite==91?6:sprite==115||sprite==116?4:0;
        return ready_ && frame<frames && image(sprite,frame,out);
    }
    bool corpse(unsigned sprite,bool mirrored,Asset& out)const{
        const unsigned id=sprite+(mirrored?62000:0);
        // Catacomb corpses use their planar views without a second copy in
        // the combined stamp bank, as the explosion pages do.
        return ready_&&corpseSpriteAdmitted(int(sprite))&&
            (image(id,0,out)||resolve(pack_,size_,count_,id,0,out));
    }
    // W1.9 objDrone's sprDrone (two frames) and the explosions' quarter-turn
    // pages (turn * 256 + frame; mirrored pages at 62000 + sprite).
    bool drone(unsigned frame,Asset& out)const{
        return ready_&&frame<2&&image(131,frame,out);
    }
    // W1.9 decoyBalloon: sprDecoyBalloon 526 until its first held Step, then
    // sprHeartBalloon 701 or sprHeartBalloonPull 700 (four frames each).
    bool balloon(unsigned sprite,unsigned frame,Asset& out)const{
        return ready_&&(sprite==526||sprite==700||sprite==701)&&frame<4&&image(sprite,frame,out);
    }
    // W1.9 Safety Jetpack's flame under the player: sprJetL/M/S 21-23, three
    // frames each.
    bool jetFlame(unsigned sprite,unsigned frame,Asset& out)const{
        return ready_&&sprite>=21&&sprite<=23&&frame<3&&image(sprite,frame,out);
    }
    bool explosion(unsigned sprite,bool mirrored,unsigned turn,unsigned frame,Asset& out)const{
        const unsigned frames=sprite==463?12:sprite==470?8:0;
        return ready_&&frame<frames&&turn<4&&resolve(pack_,size_,count_,sprite+(mirrored?62000:0),turn*256+frame,out);
    }
    bool corpseExpiry(unsigned frame,Asset& out)const{
        return ready_&&frame<12&&image(102,frame,out);
    }
    // W3.13: bind for a reload of the named bank file `source`. A level
    // handoff releases the gameplay bank and loads the same file again,
    // maybe elsewhere; at the same size the images resolved at bind move to
    // the new copy instead of validating the directory and resolving them
    // again (41 ms of the handoff). bind stays the oracle
    // (EffectMaskAssetsTest).
    bool rebind(const std::uint8_t* pack,std::size_t size,const void* source){
        if(source&&source==keptSource_&&keptPack_&&pack&&size==keptSize_&&!ready_){
            const auto move=[&](const std::uint8_t* p){return p?pack+(p-keptPack_):p;};
            const auto moveAsset=[&](Asset& a){a.mask.data=move(a.mask.data);a.low=move(a.low);a.high=move(a.high);};
            for(auto& image:surface_)moveAsset(image);
            moveAsset(shade_);
            keptPack_=pack_=pack;size_=keptSize_;count_=keptCount_;
            ready_=true;return true;
        }
        if(!bind(pack,size))return false;
        keptSource_=source;return true;
    }
    bool bind(const std::uint8_t* pack,std::size_t size){
        // Failed rebind must not leave a formerly valid, now stale view live.
        ready_=false;keptPack_=nullptr;keptSource_=nullptr;
        std::uint32_t count;
        if(!DwapPack::header(pack,size,count))return false;
        static constexpr std::uint8_t source[8]={0xc0,0x7d,0xaf,0x5f,0xbe,0x94,0x0a,0xe0};
        for(unsigned i=0;i<8;++i)if(pack[12+i]!=source[i])return false;
        // The producer guarantees strict sorted keys. Validate once at bind,
        // not once per effect/frame. Payloads may alias immutable whole/subblocks.
        for(std::uint32_t i=1;i<count;++i)
            if(u32(pack+20+std::size_t(i-1)*24)>=u32(pack+20+std::size_t(i)*24))return false;
        // Smoke, currency and the shade are required; the rest is optional
        // (a missing image fails its producer, as before).
        for(const auto& group:surfaceGroup)
            for(unsigned frame=0;frame<group.frames;++frame){
                Asset& image=surface_[group.first+frame];
                if(!resolve(pack,size,count,group.sprite,frame,image)){
                    image={};
                    if(group.sprite==84||group.sprite==133||group.sprite==134)return false;
                }
            }
        if(!resolve(pack,size,count,117,0,shade_))return false;
        pack_=keptPack_=pack;size_=keptSize_=size;count_=keptCount_=count;
        ready_=true;return true;
    }
private:
    // The cached copy of a surface image: a binary search of 30 groups
    // instead of the pack's records, and no record validation per stamp.
    bool image(unsigned sprite,unsigned frame,Asset& out)const{
        unsigned low=0,high=surfaceGroups;
        while(low<high){
            const unsigned middle=(low+high)/2;
            if(surfaceGroup[middle].sprite<sprite)low=middle+1;else high=middle;
        }
        if(low==surfaceGroups||surfaceGroup[low].sprite!=sprite||frame>=surfaceGroup[low].frames)return false;
        const Asset& cached=surface_[surfaceGroup[low].first+frame];
        if(!cached.low)return false;
        out=cached;return true;
    }
    static bool resolve(const std::uint8_t* pack,std::size_t size,std::uint32_t count,
                        unsigned id,unsigned frame,Asset& out){
        const std::size_t payload=20+std::size_t(count)*24;
        const std::uint8_t* record=DwapPack::find(pack,count,id,frame);
        if(!record)return false;
        const unsigned width=u16(record+8),height=u16(record+10),dma=u16(record+12);
        if(!width || !height || dma<width || dma%16 || u16(record+14)!=3)return false;
        const std::size_t plane=std::size_t(dma/8)*height;
        const std::size_t offset=u32(record+16),bytes=u32(record+20);
        if(offset<payload || offset%2 || offset>size || bytes>size-offset ||
           plane>bytes/3 || plane*3!=bytes)return false;
        out={{pack+offset+2*plane,unsigned(plane),width,height,dma/8},
             signedWord(record+4),signedWord(record+6),pack+offset,pack+offset+plane};
        return true;
    }
    static unsigned u16(const std::uint8_t* p){return readBE16(p);}
    static std::uint32_t u32(const std::uint8_t* p){return readBE32(p);}
    static int signedWord(const std::uint8_t* p){const unsigned n=u16(p);return n<32768?int(n):int(n)-65536;}
    Asset surface_[surfaceImages]{},shade_{};
    const std::uint8_t* pack_=nullptr;
    const std::uint8_t* entryMask_=nullptr;
    std::size_t size_=0;
    std::uint32_t count_=0;
    bool ready_=false;
    // The last bound bank, kept across release for rebind.
    const std::uint8_t* keptPack_=nullptr;
    const void* keptSource_=nullptr;
    std::size_t keptSize_=0;
    std::uint32_t keptCount_=0;
};
}
#endif

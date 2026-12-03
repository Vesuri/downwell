#pragma once
#include "core/EffectMaskAssets.h"
#include "core/ByteOrder.h"
#include "core/PaletteEffectSurface.h"
#include "core/NarrowArithmetic.h"

// Immutable offline streams, indexed once by their original planar identity.
// Queries and producer coverage remain owned by PaletteEffectSurface.
class AmigaEffectStampBank {
public:
    using Assets=downwell::EffectMaskAssets;
    static constexpr unsigned count=Assets::surfaceImages,payloadOffset=48+count*20;
    struct Entry {
        downwell::EffectMaskAssets::Asset original{};
        const unsigned char* pixels=nullptr;
        const unsigned char* mask=nullptr;
    };
private:
    Entry entries_[count]{};
    unsigned char slots_[256]{};
    bool ready_=false;
    static unsigned word(const unsigned char* p){return downwell::readBE16(p);}
    static unsigned long dword(const unsigned char* p){return downwell::readBE32(p);}
    static unsigned hash(const void* p){return (reinterpret_cast<unsigned long>(p)>>4)&255;}
public:
    bool bind(const unsigned char* bank,unsigned bytes,const downwell::EffectMaskAssets& assets){
        return bindPayload(bank,bytes,bank&&bytes>=payloadOffset?bank+payloadOffset:nullptr,
            bytes>=payloadOffset?bytes-payloadOffset:0,assets);
    }
    // Metadata is CPU-only; the independently resident payload is the sole
    // DMA source. Its offsets retain the on-disk coordinate system.
    bool bindPayload(const unsigned char* bank,unsigned bytes,const unsigned char* payload,
                     unsigned payloadBytes,const downwell::EffectMaskAssets& assets){
        ready_=false;for(auto& slot:slots_)slot=0;
        if(!bank||!payload||bytes<payloadOffset||payloadBytes!=bytes-payloadOffset||
           bank[0]!='D'||bank[1]!='W'||bank[2]!='E'||bank[3]!='F'||
           word(bank+4)!=2||word(bank+6)!=count||dword(bank+8)!=20||dword(bank+12)!=payloadOffset)return false;
        unsigned end=payloadOffset,i=0;
        for(const auto& group:Assets::surfaceGroup)for(unsigned key=0;key<group.frames;++key,++i){
            const auto* r=bank+48+i*20;
            const unsigned sprite=word(r),frame=word(r+2),width=word(r+4),height=word(r+6);
            if(sprite!=group.sprite||frame!=key)return false;
            const unsigned stride=dword(r+8),pixels=dword(r+12),mask=dword(r+16);
            // A scene's pack may lack some art (the cavern pack has no debris
            // 116 or corpse 206): such an entry stays unindexed.
            const auto* source=assets.surfaceImage(i);
            if(!width||!height||height>32||stride>8||(source&&
               (source->mask.width!=width||source->mask.height!=height||source->mask.stride!=stride)))return false;
            const unsigned span=downwell::mulu16(stride,height)*3;
            if(pixels!=end||mask!=pixels+span||mask>bytes||span>bytes-mask)return false;
            end=mask+span;
            if(!source){entries_[i]={};continue;}
            entries_[i]={*source,payload+(pixels-payloadOffset),payload+(mask-payloadOffset)};
            unsigned slot=hash(source->mask.data);
            while(slots_[slot])slot=(slot+1)&255;
            slots_[slot]=i+1;
        }
        return ready_=end==bytes;
    }
    // The census kinds: smoke 0, currency 1, other 2 (DownwellEffectBlit).
    unsigned kind(const Entry* entry)const{
        const unsigned i=unsigned(entry-entries_);
        return i>=9&&i<18?0:i>=46&&i<54?1:2;
    }
    const Entry* find(const downwell::PaletteEffectSurface<>::Mask& mask,
                      const unsigned char* low,const unsigned char* high)const{
        if(!ready_)return nullptr;
        for(unsigned slot=hash(mask.data);slots_[slot];slot=(slot+1)&255){
            const auto& entry=entries_[slots_[slot]-1];const auto& original=entry.original;
            if(original.mask.data==mask.data&&original.low==low&&original.high==high&&
               original.mask.width==mask.width&&original.mask.height==mask.height&&
               original.mask.stride==mask.stride&&original.mask.bytes==mask.bytes)return &entry;
        }
        return nullptr;
    }
};

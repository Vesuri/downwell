#ifndef DOWNWELL_AMIGA_ACTOR_FRAMES_H
#define DOWNWELL_AMIGA_ACTOR_FRAMES_H
#include "AmigaRenderer.h"
#include "core/ByteOrder.h"

// Immutable render ownership, prepared before the first gameplay frame. This
// bank remains in ordinary memory: only the existing channel buffers use DMA.
// Frame numbers have sparse 256-frame variant pages (0, 256 and 768, and
// W1.7's afterimage pages 1024..2047, W1.11's low-health red 2048..2559).
class AmigaActorFrames {
public:
    struct Frame {
        WORD originX, originY, width, height;
        const UBYTE* pack;   // nullptr: no frame at this index
        const UBYTE* end;
        // Side 0's records, then side 1's, in the shared part pool.
        const UBYTE* const* parts;
        UBYTE partCount[2];
        // W1.41: the unflipped record's planes (nullptr: draw by lookup),
        // and the rows [opaque[0], opaque[1]) any pixel is in, found at the
        // first draw (opaque[1] 0: not yet; an empty frame is 255..255).
        const UBYTE* data;
        mutable UBYTE opaque[2];
        // W1.41: a frame whose pixels lie in one source word keeps that
        // word's opaque rows as (low, high) pairs in ordinary memory, from
        // the first draw: column word wordX (0xff: none or not one word).
        mutable const UWORD* wordRows;
        mutable UBYTE wordX;
        void bounds(int x,int y,int flip,int& left,int& top,int& w,int& h)const {
            left=flip?x+originX-width:x-originX;top=y-originY;w=width;h=height;
        }
        unsigned planeBytes()const{return unsigned(width+15)/16*2;}
        // Rows of planes 0 and 1 that hold a pixel; Chip reads, once.
        void findOpaque()const{
            const unsigned bytes=planeBytes(),plane=bytes*unsigned(height);
            unsigned first=255,last=255;
            for(unsigned row=0;row<unsigned(height);++row){
                const UBYTE* p=data+row*bytes;bool any=false;
                for(unsigned i=0;i<bytes&&!any;++i)any=(p[i]|p[plane+i])!=0;
                if(!any)continue;
                if(first==255)first=row;
                last=row+1;
            }
            opaque[0]=UBYTE(first);opaque[1]=UBYTE(last);
            wordX=0xff;wordRows=nullptr;
            if(first==255)return;
            unsigned used=0;
            for(unsigned row=first;row<last;++row)for(unsigned i=0;i<bytes;++i)
                if(data[row*bytes+i]|data[plane+row*bytes+i])used|=1u<<(i/2);
            if(used&(used-1))return; // more than one word
            unsigned word=0;while(!(used&(1u<<word)))++word;
            UWORD* rows=wordPool(2*(last-first));
            if(!rows)return;
            for(unsigned row=first;row<last;++row){
                const UBYTE* p=data+row*bytes+word*2;
                rows[2*(row-first)]=UWORD(p[0]<<8|p[1]);
                rows[2*(row-first)+1]=UWORD(p[plane]<<8|p[plane+1]);
            }
            wordRows=rows;wordX=UBYTE(word);
        }
        // Shared by every frame of the bank, filled in draw order; frames
        // past its end draw from the pack. Reset with the bank.
        static UWORD* wordPool(unsigned words){
            if(words>poolWords-poolUsed())return nullptr;
            UWORD* p=pool()+poolUsed();poolUsed()+=words;return p;
        }
        static constexpr unsigned poolWords=2048;
        static UWORD* pool(){static UWORD words[poolWords];return words;}
        static unsigned& poolUsed(){static unsigned used=0;return used;}
        // A3.2: bumped whenever the draw-time caches restart (prepare,
        // rebind), so caches keyed by Frame address start empty too.
        static unsigned& generation(){static unsigned value=0;return value;}
        bool part(unsigned index,int flip,AmigaResolvedSpritePart& out)const {
            const unsigned side=flip?1:0;
            if(index>=partCount[side])return false;
            out={pack,end,parts[side?partCount[0]+index:index],partCount[side]};return true;
        }
    };
private:
    // W1.4 gun art: 592 cavern and 622 reference frames (was under 512).
    // W1.7 combo art, afterimages and upgrade icons: 936 cavern and 960
    // reference frames. W1.10 per-style player art (styles 1-4, with
    // afterimages): 1,274 cavern and 1,298 reference frames, resolving 747
    // and 805 hardware sprite parts (most frames are CPU-drawn, with none).
    // W1.11's low-health red pages (250 frames): 1,579 cavern and 1,603
    // reference frames, no new parts. C1.2's catacomb scenery (573-575,
    // 580, 581): 1,596 cavern, 1,620 catacomb and 1,670 reference frames.
    static constexpr unsigned sprites=741,pages=10,partCapacity=1024;
#if !defined(DOWNWELL_PLATFORM_AMIGA) || defined(DOWNWELL_REPLAY_VERIFY) || defined(DOWNWELL_PLANE_BANK_VERIFY)
    // The full reference catalogue includes the Squid ink sizes, both
    // vertical poses, corpse and turn flash.
    static constexpr unsigned capacity=2016;
#else
    static constexpr unsigned capacity=1744;
#endif
    // W1.9's explosions (463, 470), drone (131), balloon (526, 700, 701) and jetpack flame (21-23) are drawn only on the CPU
    // effect surface, which resolves them from the pack itself
    // (tools/amiga_scene_contract.py SURFACE_ONLY_IDS): no actor frames.
    static bool surfaceOnly(unsigned sprite){
        return sprite==463||sprite==470||sprite==131||sprite==526||sprite==700||sprite==701||
            (sprite>=21&&sprite<=23);
    }
    // Frames of sprite s, page p occupy [base_[k],base_[k+1]), k=s*pages+p.
    UWORD base_[sprites*pages+1]{};
    Frame frames_[capacity]{};
    const UBYTE* parts_[partCapacity]{};
    bool ready_=false;
    // W3.13: the bank the table was prepared from, kept across invalidate.
    const UBYTE* keptPack_=nullptr;
    ULONG keptBytes_=0;
    const void* keptSource_=nullptr;
    unsigned partsUsed_=0;
    static unsigned word(const UBYTE* p){return downwell::readBE16(p);}
    static unsigned longword(const UBYTE* p){return downwell::readBE32(p);}
public:
    void invalidate(){ready_=false;}
    // W3.13: the table is a pure function of the bank's bytes. Each level
    // handoff releases the gameplay bank (the clear scene reuses its room)
    // and loads the same file again, maybe at another address. rebind keeps
    // the table prepared from `source` and moves its pack pointers to the
    // new copy instead of preparing it again (486 ms of the 1.1 s level
    // handoff on world-one). Another source, or a bank of another size,
    // prepares afresh; prepare stays the oracle (AmigaRendererTest).
    bool rebind(const UBYTE* pack,const UBYTE* end,const void* source){
        if(source&&source==keptSource_&&keptPack_&&pack&&end>=pack&&
           ULONG(end-pack)==keptBytes_&&!ready_){
            const auto offset=[&](const UBYTE* p){
                return pack+(p-keptPack_);
            };
            // The draw-time caches start empty, as after prepare: the word
            // pool kept full of the last level's frames leaves none for
            // the next level's (0.3 ms an update in the actors part).
            Frame::poolUsed()=0;++Frame::generation();
            for(auto& f:frames_){
                if(!f.pack)continue;
                f.pack=pack;f.end=end;
                if(f.data)f.data=offset(f.data);
                f.opaque[0]=f.opaque[1]=0;f.wordRows=nullptr;f.wordX=0xff;
            }
            for(unsigned i=0;i<partsUsed_;++i)parts_[i]=offset(parts_[i]);
            keptPack_=pack;ready_=true;return true;
        }
        if(!prepare(pack,end))return false;
        keptSource_=source;return true;
    }
    bool prepare(const UBYTE* pack,const UBYTE* end){
        ready_=false;keptPack_=nullptr;keptSource_=nullptr;
        Frame::poolUsed()=0;++Frame::generation();
        // Count each sprite page's span into base_[k+1], then accumulate.
        for(auto& n:base_)n=0;
        for(auto& f:frames_)f.pack=nullptr;
        if(!pack||end<pack||end-pack<20||pack[0]!='D'||pack[1]!='W'||
            pack[2]!='A'||pack[3]!='P'||word(pack+4)!=2||word(pack+6)!=20)return false;
        const unsigned count=longword(pack+8);
        if(count>unsigned(end-pack-20)/24)return false;
        const auto* directory=pack+20;
#ifndef DOWNWELL_REFERENCE_ACTOR_FRAME_PREPARE
        const auto* directoryEnd=directory+count*24;
        const auto* hardware=directoryEnd;
        unsigned previous=0;
#endif
        for(unsigned i=0;i<count;++i){
            const auto* r=directory+i*24;
#ifdef DOWNWELL_REFERENCE_ACTOR_FRAME_PREPARE
            const unsigned sprite=word(r),frame=word(r+2);
#else
            const unsigned key=longword(r),sprite=key>>16,frame=key&0xffff;
            if(i&&key<=previous)return false;
            previous=key;
            if(sprite>=63000&&hardware==directoryEnd)hardware=r;
#endif
            if(sprite>=sprites||surfaceOnly(sprite)||frame>=downwellBlueFrameOffset)continue;
            if(frame>=pages*256)return false;
            auto& span=base_[sprite*pages+frame/256+1];
            if(span<=frame%256)span=frame%256+1;
        }
        unsigned used=0;
        for(unsigned k=1;k<=sprites*pages;++k){
            if(base_[k]>capacity-used)return false;
            used+=base_[k];base_[k]=used;
        }
        unsigned partsUsed=0;
        for(unsigned i=0;i<count;++i){
            const auto* r=directory+i*24;const unsigned sprite=word(r);
#ifdef DOWNWELL_REFERENCE_ACTOR_FRAME_PREPARE
            if(sprite>=sprites)continue;
#else
            if(sprite>=sprites)break;
#endif
            if(surfaceOnly(sprite))continue;
            const unsigned frame=word(r+2);
            if(frame>=downwellBlueFrameOffset)continue;
            const unsigned index=base_[sprite*pages+frame/256]+frame%256;
            auto& f=frames_[index];
            if(f.pack)return false;
#ifdef DOWNWELL_REFERENCE_ACTOR_FRAME_PREPARE
            int left,top,width,height;
            if(!amigaRendererAssetBounds(pack,end,sprite,frame,0,0,0,
                &left,&top,&width,&height))return false;
            const int originX=-left,originY=-top;
#else
            const int originX=WORD(word(r+4)),originY=WORD(word(r+6));
            const int width=word(r+8),height=word(r+10);
#endif
            if(originX<-32767||originY<-32767||width>32767||height>32767)return false;
            f.originX=WORD(originX);f.originY=WORD(originY);f.width=WORD(width);f.height=WORD(height);
            f.pack=pack;f.end=end;f.parts=parts_+partsUsed;f.partCount[0]=f.partCount[1]=0;
            f.wordRows=nullptr;f.wordX=0xff;
            // The record's own planes when its geometry is the plain one
            // amigaRendererDrawAsset reads (two-plane rows, whole words).
            {
                const ULONG offset=longword(r+16),bytes=longword(r+20);
                const unsigned planeBytes=word(r+12)>>3;
                f.data=nullptr;f.opaque[0]=f.opaque[1]=0;
                if(height<=254&&planeBytes==unsigned(width+15)/16*2&&offset<=ULONG(end-pack)&&
                   bytes<=ULONG(end-pack)-offset&&bytes>=2ul*planeBytes*unsigned(height))f.data=pack+offset;
            }
            for(unsigned side=0;side<2;++side){
#ifdef DOWNWELL_REFERENCE_ACTOR_FRAME_PREPARE
                AmigaResolvedSpritePart part;
                if(!amigaRendererResolveSpritePart(&part,pack,end,sprite,frame,0,side))continue;
                if(part.partCount>4||part.partCount>partCapacity-partsUsed)return false;
                f.partCount[side]=UBYTE(part.partCount);parts_[partsUsed++]=part.record;
                for(unsigned p=1;p<f.partCount[side];++p){
                    if(!amigaRendererResolveSpritePart(&part,pack,end,sprite,frame,p,side)||
                        part.partCount!=f.partCount[side])return false;
                    parts_[partsUsed++]=part.record;
                }
#else
                // The hardware keys follow the same sprite/frame order.
                // Even a missing side only walks forward in the directory.
                const unsigned key=((63000+sprite)<<16)|(frame*8+side*4);
                while(hardware!=directoryEnd&&longword(hardware)<key)hardware+=24;
                if(hardware==directoryEnd||longword(hardware)!=key)continue;
                const unsigned partCount=hardware[14];
                if(!partCount)continue;
                if(partCount>4||partCount>partCapacity-partsUsed)return false;
                f.partCount[side]=UBYTE(partCount);
                for(unsigned part=0;part<partCount;++part,hardware+=24){
                    if(hardware==directoryEnd||longword(hardware)!=key+part||hardware[14]!=partCount)return false;
                    parts_[partsUsed++]=hardware;
                }
#endif
            }
        }
        partsUsed_=partsUsed;keptPack_=pack;keptBytes_=ULONG(end-pack);
        ready_=true;return true;
    }
    const Frame* find(unsigned sprite,unsigned frame)const {
        if(!ready_||sprite>=sprites||frame>=pages*256)return nullptr;
        const unsigned k=sprite*pages+frame/256,index=base_[k]+frame%256;
        if(index>=base_[k+1])return nullptr;
        return frames_[index].pack?&frames_[index]:nullptr;
    }
};
#endif

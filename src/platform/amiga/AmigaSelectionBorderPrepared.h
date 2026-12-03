#ifndef DOWNWELL_AMIGA_SELECTION_BORDER_PREPARED_H
#define DOWNWELL_AMIGA_SELECTION_BORDER_PREPARED_H
#include "AmigaSelectionLayer.h"
#include "framework/Bitmap.h"
#include "core/LevelUpgradeArt.h"
#include "core/DwapPack.h"

// Host-composed repetitions, not a runtime tile cache. Keep the original last
// tile's lower tail: the next repetition must not paint over a finite loop.
struct AmigaSelectionBorderPrepared {
    static unsigned word(const UBYTE* p){return downwell::readBE16(p);}
    static unsigned longword(const UBYTE* p){return downwell::readBE32(p);}
    static const UBYTE* find(const UBYTE* pack,const UBYTE* end,unsigned id,unsigned frame){
        const UBYTE* r=downwell::DwapPack::find(pack,end,id,frame);
        if(!r)return nullptr;
        const unsigned payload=20+longword(pack+8)*24;
        const unsigned w=word(r+8),h=word(r+10),dma=word(r+12),
            offset=longword(r+16),bytes=longword(r+20);
        if(!w||!h||dma<w||(dma&15)||word(r+14)!=3||offset<payload||
            offset>unsigned(end-pack)||bytes>unsigned(end-pack)-offset||
            bytes!=(dma/8)*h*3||bytes/3>65535)return nullptr;
        return r;
    }
    static void copy(Bitmap& target,const UBYTE* pack,const UBYTE* r,
                     int x,int y,unsigned sourceY,unsigned height,int width=160){
        int sx=0,sy=int(sourceY),w=int(word(r+8)),h=int(height);
        if(x<0){sx=-x;w+=x;x=0;}
        if(y<0){sy-=y;h+=y;y=0;}
        if(x+w>width)w=width-x;if(y+h>608)h=608-y;
        if(w<=0||h<=0)return;
        Bitmap source(const_cast<UBYTE*>(pack+longword(r+16)),word(r+8),word(r+10),2,false,false,word(r+12));
        Bitmap mask(static_cast<UBYTE*>(source.data)+source.bitplaneSizeInBytes*2,
            source.width,source.height,1,false,false,source.dataWidth);
        target.copyWithMask(source,mask,x,y,sx,sy,sx,sy,w,h);
    }
    // W1.44: columns renders only the well's visible wall columns, x 0-32
    // and 128-160, as one 64-pixel canvas (the right pair 96 pixels left).
    static constexpr int columnsWidth=64,columnsShift=96;
    static bool render(UBYTE* target,const UBYTE* pack,const UBYTE* end,int area,int row,bool columns=false){
        if(!target||row<0||row>36)return false;
        const UBYTE* tiles[4];const UBYTE* strips[4];
        const unsigned counts[4]={unsigned(row+1),unsigned(row+1),unsigned(37-row),unsigned(37-row)};
        for(unsigned i=0;i<4;++i){
            const unsigned id=downwell::levelBorderSprite(area+int(i/2)),frame=i%2?7:13;
            tiles[i]=find(pack,end,id,frame);strips[i]=find(pack,end,id,256+frame);
            if(!tiles[i]||!strips[i])return false;
            const auto* t=tiles[i];const auto* s=strips[i];
            if((word(t+10)!=16&&word(t+10)!=32)||word(s+10)!=9*16+word(t+10)-16||
                word(s+4)!=word(t+4)||word(s+6)!=word(t+6)||word(s+8)!=word(t+8))return false;
        }
        const int width=columns?columnsWidth:160;
        Bitmap output(target,width,608,2,false,false,columns?columnsWidth:176);
        output.clear(0,0,columns?columnsWidth:176,608);
        const int anchors[4]={0,160,8,152};
        for(unsigned i=0;i<4;++i){
            const auto* t=tiles[i];
            const int x=anchors[i]-static_cast<short>(word(t+4))-(columns&&(i&1)?columnsShift:0);
            const int y=(i<2?0:row*16)-static_cast<short>(word(t+6));
            const unsigned body=counts[i]*16;
            for(unsigned offset=0;offset<body;){
                const unsigned height=body-offset<128?body-offset:128;
                copy(output,pack,strips[i],x,y+int(offset),offset?16:0,height,width);
                offset+=height;
            }
            if(word(t+10)>16)copy(output,pack,t,x,y+int(body),16,word(t+10)-16,width);
        }
        return true;
    }
};
#endif

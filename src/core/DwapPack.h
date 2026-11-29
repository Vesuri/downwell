#ifndef DOWNWELL_CORE_DWAP_PACK_H
#define DOWNWELL_CORE_DWAP_PACK_H
#include "ByteOrder.h"
#include <cstddef>
namespace downwell {
// Packed artwork ("DWAP" version 2): a 20-byte header, then a directory of
// 24-byte records sorted by key (id << 16 | frame), then the payload. A
// record holds the key, signed origin x/y at +4/+6, width/height at +8/+10,
// DMA width at +12, flags at +14, payload offset at +16 and length at +20.
// AmigaRenderer.c, which is C, keeps its own reader.
struct DwapPack {
    static constexpr unsigned headerBytes=20,recordBytes=24;
    // Validates the header and that the directory fits; sets the record count.
    static bool header(const std::uint8_t* pack,std::size_t size,std::uint32_t& count){
        if(!pack||size<headerBytes||readBE32(pack)!=0x44574150u||readBE16(pack+4)!=2||
            readBE16(pack+6)!=headerBytes)return false;
        count=readBE32(pack+8);
        return count<=(size-headerBytes)/recordBytes;
    }
    // Binary search of a directory already checked by header().
    static const std::uint8_t* find(const std::uint8_t* pack,std::uint32_t count,unsigned id,unsigned frame){
        const std::uint32_t key=(std::uint32_t(id)<<16)|frame;
        std::uint32_t first=0,last=count;
        while(first<last){
            const std::uint32_t middle=first+(last-first)/2;
            const std::uint8_t* record=pack+headerBytes+std::size_t(middle)*recordBytes;
            const std::uint32_t found=readBE32(record);
            if(found<key)first=middle+1;
            else if(found>key)last=middle;
            else return record;
        }
        return nullptr;
    }
    static const std::uint8_t* find(const std::uint8_t* pack,const std::uint8_t* end,unsigned id,unsigned frame){
        std::uint32_t count;
        if(!pack||!end||end<pack||!header(pack,std::size_t(end-pack),count))return nullptr;
        return find(pack,count,id,frame);
    }
};
}
#endif

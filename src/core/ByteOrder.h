#ifndef DOWNWELL_CORE_BYTE_ORDER_H
#define DOWNWELL_CORE_BYTE_ORDER_H
#include <cstdint>
namespace downwell {
// Byte-wise reads: any alignment, any host.
inline std::uint16_t readBE16(const std::uint8_t* p){return std::uint16_t((unsigned(p[0])<<8)|p[1]);}
inline std::uint32_t readBE32(const std::uint8_t* p){return (std::uint32_t(readBE16(p))<<16)|readBE16(p+2);}
inline std::uint16_t readLE16(const std::uint8_t* p){return std::uint16_t(p[0]|(unsigned(p[1])<<8));}
inline std::uint32_t readLE32(const std::uint8_t* p){return readLE16(p)|(std::uint32_t(readLE16(p+2))<<16);}
inline std::uint64_t readLE64(const std::uint8_t* p){return readLE32(p)|(std::uint64_t(readLE32(p+4))<<32);}
// Word-aligned big-endian data: a single load on a big-endian host (the
// Amiga), the byte-wise read elsewhere.
inline std::uint16_t loadBE16(const std::uint8_t* p){
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__==__ORDER_BIG_ENDIAN__
    return *static_cast<const std::uint16_t*>(__builtin_assume_aligned(p,2));
#else
    return readBE16(p);
#endif
}
inline std::uint32_t loadBE32(const std::uint8_t* p){return (std::uint32_t(loadBE16(p))<<16)|loadBE16(p+2);}
}
#endif

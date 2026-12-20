#include "AmigaRenderer.h"
#include "AmigaProfileCounters.h"
#include <string.h>

extern int amigaBlitterDrawPlanarMasked(
    const UBYTE* source, const UBYTE* mask,
    UWORD sourceWidth, UWORD sourceHeight, UWORD sourceDataWidth,
    UBYTE* destination, UWORD destinationHeight,
    UWORD destinationX, UWORD destinationY,
    UWORD sourceX, UWORD sourceY, UWORD width, UWORD height, int outputPen,
    UWORD planes);
extern int amigaBlitterClearPlanar(UBYTE* destination,
                                   UWORD height, UWORD planes);
extern int amigaBlitterSolidRect(UBYTE*, UWORD, UWORD, UWORD, UWORD, UWORD, UWORD, UWORD);

static UWORD readWord(const UBYTE* data) {
#ifdef DOWNWELL_PLATFORM_AMIGA
    return *(const UWORD*)data; // DWAP fields/rows are word-aligned, native big endian.
#else
    return (UWORD)(((UWORD)data[0] << 8) | data[1]);
#endif
}

static ULONG readLong(const UBYTE* data) {
#ifdef DOWNWELL_PLATFORM_AMIGA
    return *(const ULONG*)data;
#else
    return ((ULONG)readWord(data) << 16) | readWord(data + 2);
#endif
}

static void writeWord(UBYTE* data, UWORD value) {
#ifdef DOWNWELL_PLATFORM_AMIGA
    *(UWORD*)data = value;
#else
    data[0] = (UBYTE)(value >> 8);
    data[1] = (UBYTE)value;
#endif
}

static int drawsBluePlane(const AmigaRenderer* renderer) {
    return renderer->gameHasBluePlane && renderer->target == renderer->game;
}

static void mergePlaneWord(UBYTE* word, UWORD mask, UWORD paint) {
    const UWORD old = readWord(word);
    const UWORD value = (old & (UWORD)~mask) | (paint & mask);
    if (value != old) writeWord(word, value);
}

void amigaRendererDrawPlanarWord(AmigaRenderer* renderer,int x,int y,UWORD bits,UWORD low,UWORD high) {
    int left,right,first,last,column,shift,part;
    unsigned row;
    ULONG planeBytes;
    if(!bits || x<=-16 || x>=downwellVisibleWidth || y<0 || y>=downwellDisplayHeight ||
       y<renderer->clipY || y>=renderer->clipY+renderer->clipHeight)return;
    left=renderer->clipX>0?renderer->clipX:0;
    right=renderer->clipX+renderer->clipWidth;
    if(right>downwellVisibleWidth)right=downwellVisibleWidth;
    first=x>left?x:left;last=x+16<right?x+16:right;
    if(first>=last)return;
    bits&=(UWORD)(0xffffu>>(first-x));
    bits&=(UWORD)(0xffffu<<(16-(last-x)));
    column=x>=0?x/16:-1;shift=x-column*16;
    row=(unsigned)y;planeBytes=downwellPlaneBytes;
    if(renderer->target==renderer->game){
        row=(UWORD)(renderer->gameOrigin+row)%downwellGameRingHeight;
        planeBytes=downwellGameRingPlaneBytes;
    }
    for(part=0;part<(shift?2:1);++part){
        unsigned plane;
        const UWORD colors[2]={low,high};
        const int destination=column+part;
        const UWORD mask=part?(UWORD)((ULONG)bits<<(16-shift)):(UWORD)(bits>>shift);
        UBYTE* word;
        if(!mask || destination<0 || destination>=downwellDmaWidth/16)continue;
        word=renderer->target+row*downwellBytesPerPlaneLine+destination*2;
        for(plane=0;plane<2;++plane){
            const UWORD old=readWord(word);
            const UWORD paint=part?(UWORD)((ULONG)colors[plane]<<(16-shift)):(UWORD)(colors[plane]>>shift);
            const UWORD value=(old&(UWORD)~mask)|(paint&mask);
            if(value!=old)writeWord(word,value);
            word+=planeBytes;
        }
        if (drawsBluePlane(renderer)) mergePlaneWord(word, mask, 0);
    }
}

void amigaRendererDrawCoverageWord(AmigaRenderer* renderer,int x,int y,UWORD bits,unsigned pen) {
    amigaRendererDrawPlanarWord(renderer,x,y,bits,pen&1u?bits:0,pen&2u?bits:0);
}

void amigaRendererDrawTextWords(AmigaRenderer* r,int x,int y,
    const UWORD* mask,const UWORD* white,unsigned words,unsigned height,unsigned stride) {
    amigaRendererDrawTextWordsPen(r,x,y,mask,white,words,height,stride,2);
}

void amigaRendererDrawTextWordsPen(AmigaRenderer* r,int x,int y,
    const UWORD* mask,const UWORD* white,unsigned words,unsigned height,unsigned stride,unsigned pen) {
    int left=r->clipX>0?r->clipX:0, right=r->clipX+r->clipWidth;
    int top=r->clipY>0?r->clipY:0, bottom=r->clipY+r->clipHeight;
    int base,first,last,shift,column,row,endRow;
    unsigned physical,ringHeight;
    ULONG planeBytes;
    UWORD clips[9];
    UBYTE* dest;
    const int blue = drawsBluePlane(r);
    if(!words || words>8 || !height)return;
    if(right>downwellVisibleWidth)right=downwellVisibleWidth;
    if(bottom>downwellDisplayHeight)bottom=downwellDisplayHeight;
    if(x>left)left=x;
    if(x+(int)words*16<right)right=x+(int)words*16;
    if(y>top)top=y;
    if(y+(int)height<bottom)bottom=y+(int)height;
    if(left>=right || top>=bottom)return;
    base=x>=0?x/16:-((-x+15)/16);
    shift=x-base*16;
    first=left/16;last=(right+15)/16;
    for(column=first;column<last;++column) {
        int begin=left-column*16,end=right-column*16;
        UWORD clip=0xffffu;
        if(begin>0)clip>>=begin;
        if(end<16)clip&=(UWORD)(0xffffu<<(16-end));
        clips[column-first]=clip;
    }
    ringHeight=r->target==r->game?downwellGameRingHeight:downwellDisplayHeight;
    planeBytes=ringHeight*downwellBytesPerPlaneLine;
    physical=(unsigned)top;
    if(r->target==r->game)physical=(UWORD)(r->gameOrigin+physical)%downwellGameRingHeight;
    dest=r->target+physical*downwellBytesPerPlaneLine+first*2;
    mask+=(top-y)*stride;white+=(top-y)*stride;
    endRow=bottom-top;
    for(row=0;row<endRow;++row) {
        UBYTE* out=dest;
        for(column=first;column<last;++column,out+=2) {
            const int source=column-base;
            UWORD bits=0,ink=0;
            if(source>=0 && source<(int)words) {
                bits=mask[source]>>shift;ink=white[source]>>shift;
            }
            if(shift && source>0 && source<=(int)words) {
                bits|=(UWORD)(mask[source-1]<<(16-shift));
                ink|=(UWORD)(white[source-1]<<(16-shift));
            }
            bits&=clips[column-first];
            if(bits) {
                writeWord(out,(readWord(out)&(UWORD)~bits)|(pen&1u?ink&bits:0));
                writeWord(out+planeBytes,(readWord(out+planeBytes)&(UWORD)~bits)|(pen&2u?ink&bits:0));
                if (blue) mergePlaneWord(out+2*planeBytes,bits,pen&4u?ink:0);
            }
        }
        mask+=stride;white+=stride;
        dest+=downwellBytesPerPlaneLine;
        if(++physical==ringHeight) {physical=0;dest-=planeBytes;}
    }
}

static void setPixel(AmigaRenderer* renderer, int x, int y, unsigned pen) {
    UBYTE* row;
    UBYTE mask;
    ULONG planeBytes = downwellPlaneBytes;
    int targetY = y;
    if (x < renderer->clipX || y < renderer->clipY ||
        x >= renderer->clipX + renderer->clipWidth ||
        y >= renderer->clipY + renderer->clipHeight ||
        x < 0 || x >= downwellVisibleWidth ||
        y < 0 || y >= downwellDisplayHeight)
        return;
    if (renderer->target == renderer->game) {
        targetY = (int)((UWORD)(renderer->gameOrigin + (unsigned)y) %
                        downwellGameRingHeight);
        planeBytes = downwellGameRingPlaneBytes;
    }
    row = renderer->target + targetY * downwellBytesPerPlaneLine;
    mask = (UBYTE)(0x80u >> (x & 7));
    row[x >> 3] &= (UBYTE)~mask;
    row[planeBytes + (x >> 3)] &= (UBYTE)~mask;
    if (pen & 1u) row[x >> 3] |= mask;
    if (pen & 2u) row[planeBytes + (x >> 3)] |= mask;
    if (drawsBluePlane(renderer)) {
        UBYTE* blue = row + 2*planeBytes + (x >> 3);
        *blue = (*blue & (UBYTE)~mask) | (pen & 4u ? mask : 0);
    }
}

static UBYTE sourceSpanByte(const UBYTE* row, int planeBytes, int sourceX) {
    int sourceByte;
    int shift;
    UWORD window;
    if (sourceX < 0)
        return sourceX > -8 && planeBytes > 0
                   ? (UBYTE)(row[0] >> -sourceX) : 0;
    sourceByte = sourceX >> 3;
    shift = sourceX & 7;
    if (sourceByte >= planeBytes)
        return 0;
    window = (UWORD)row[sourceByte] << 8;
    if (sourceByte + 1 < planeBytes)
        window |= row[sourceByte + 1];
    return (UBYTE)((window << shift) >> 8);
}

static UBYTE spanMask(int first, int last) {
    UBYTE mask = 0;
    int bit;
    for (bit = first; bit < last; ++bit)
        mask |= (UBYTE)(0x80u >> bit);
    return mask;
}

static UWORD sourceSpanWord(const UBYTE* row, int planeBytes, int x) {
    unsigned byte, shift;
    ULONG window;
    if (x < 0) return (UWORD)(readWord(row) >> -x);
    byte = (unsigned)(x >> 4) * 2;
    if (byte >= (unsigned)planeBytes) return 0;
    shift = x & 15;
    window = (ULONG)readWord(row + byte) << 16;
    if (byte + 2 < (unsigned)planeBytes) window |= readWord(row + byte + 2);
    return (UWORD)((window << shift) >> 16);
}

/*
 * The packed assets already contain native one-bit planes.  Compose one
 * destination byte at a time instead of sending every set source pixel
 * through setPixel().  Apart from the two clipped edge bytes this turns eight
 * source tests and sixteen Chip-RAM read/modify/writes into one planar span.
 */
static void drawAssetNormal(AmigaRenderer* renderer,
                            const UBYTE* data,
                            int originX, int originY,
                            int width, int height, int planeBytes,
                            int anchorX, int anchorY, int outputPen) {
    const int left = anchorX - originX;
    const int top = anchorY - originY;
    int clipLeft = renderer->clipX;
    int clipTop = renderer->clipY;
    int clipRight = renderer->clipX + renderer->clipWidth;
    int clipBottom = renderer->clipY + renderer->clipHeight;
    int firstY;
    int lastY;
    int y;
    ULONG destinationPlaneBytes;
    const int blue = drawsBluePlane(renderer);
    int small, refused = 0;

    if (clipLeft < 0) clipLeft = 0;
    if (clipTop < 0) clipTop = 0;
    if (clipRight > downwellVisibleWidth) clipRight = downwellVisibleWidth;
    if (clipBottom > downwellDisplayHeight)
        clipBottom = downwellDisplayHeight;
    if (clipLeft < left) clipLeft = left;
    if (clipTop < top) clipTop = top;
    if (clipRight > left + width) clipRight = left + width;
    if (clipBottom > top + height) clipBottom = top + height;
    if (clipLeft >= clipRight || clipTop >= clipBottom)
        return;

    firstY = clipTop;
    lastY = clipBottom;
    destinationPlaneBytes = renderer->target == renderer->game
                                ? downwellGameRingPlaneBytes
                                : downwellPlaneBytes;
    /* The ammo animation emits 184 overlapping 12x8 assets. Each fits one
       aligned word; setting up/draining two masked blits per tiny asset costs
       much more than these native word operations. The existing blitter
       wrappers drain before returning, so CPU writes cannot race pending DMA.
       Keep the general clipped/ring paths below for all other geometry. */
    if (renderer->target == renderer->hud && planeBytes == 2 && width <= 16 &&
        height <= 8 && left >= 0 && !(left & 15)) {
        const UWORD clipMask = (UWORD)((0xffffu >> (clipLeft - left)) &
            (0xffffu << (16 - (clipRight - left))));
        const ULONG sourcePlaneBytes = 2u * (unsigned)height;
        const UBYTE* source = data + 2 * (firstY - top);
        UBYTE* target = renderer->target + firstY * downwellBytesPerPlaneLine + (left >> 3);
        for (y = firstY; y < lastY; ++y) {
            UWORD low = readWord(source);
            UWORD high = readWord(source + sourcePlaneBytes);
            const UWORD mask = (low | high) & clipMask;
            if (mask) {
                if (outputPen >= 0) {
                    low = outputPen & 1 ? 0xffff : 0;
                    high = outputPen & 2 ? 0xffff : 0;
                }
                writeWord(target, (readWord(target) & (UWORD)~mask) | (low & mask));
                writeWord(target + destinationPlaneBytes,
                    (readWord(target + destinationPlaneBytes) & (UWORD)~mask) | (high & mask));
            }
            source += 2;
            target += downwellBytesPerPlaneLine;
        }
        return;
    }
    /* Small tiles use the same clipped word compositor as HUD artwork.
       Resolve the circular row once, then advance/wrap pointers; no per-byte
       ring arithmetic or blitter setup is needed for a short exposed strip.
       One-word assets (hitWallFx's 30-row frames) take it at any height:
       a row costs a few word writes, less than two drained masked blits.
       W3.12: without the blitter (the Fast RAM scratch layers) wide assets
       take its word loop too, not the byte loop below: the open shop
       menu's whole-box redraws cost about 120 ms an update that way. */
    small = width <= 32 && (lastY-firstY <= 24 || planeBytes == 2);
    /* Wide art blits; art outside the Chip plane banks (the blue frames)
       is refused before any row is written and takes the word loop. */
    if (renderer->blitterEnabled && !small) {
        const ULONG sourcePlaneBytes = (ULONG)(UWORD)planeBytes * (UWORD)height;
        int remaining = lastY - firstY;
        int sourceY = firstY - top;
        unsigned targetY = (unsigned)firstY;
        const unsigned targetHeight = renderer->target == renderer->game
                                          ? downwellGameRingHeight
                                          : downwellDisplayHeight;
        if (renderer->target == renderer->game)
            targetY = (UWORD)(renderer->gameOrigin + targetY) % downwellGameRingHeight;
        while (remaining > 0) {
            int rows = remaining;
            if (rows > (int)(targetHeight - targetY))
                rows = (int)(targetHeight - targetY);
            if (!amigaBlitterDrawPlanarMasked(
                    data, data + sourcePlaneBytes * 2,
                    (UWORD)width, (UWORD)height, (UWORD)(planeBytes * 8),
                    renderer->target, (UWORD)targetHeight,
                    (UWORD)clipLeft, (UWORD)targetY,
                    (UWORD)(clipLeft - left), (UWORD)sourceY,
                    (UWORD)(clipRight - clipLeft), (UWORD)rows, outputPen,
                    (UWORD)(blue ? 3 : 2)))
                break;
            remaining -= rows;
            sourceY += rows;
            targetY = 0;
        }
        if (remaining == 0)
            return;
        refused = remaining == lastY - firstY;
    }
    if ((small || !renderer->blitterEnabled || refused) && !(planeBytes & 1)) {
        const int firstWord = clipLeft >> 4, lastWord = (clipRight-1) >> 4;
        const UWORD firstMask = (UWORD)(0xffffu >> (clipLeft & 15));
        const UWORD lastMask = (UWORD)(0xffffu << (15 - ((clipRight-1) & 15)));
        const ULONG sourcePlaneBytes = (ULONG)(UWORD)planeBytes * (UWORD)height;
        const unsigned targetHeight = renderer->target == renderer->game
            ? downwellGameRingHeight : downwellDisplayHeight;
        unsigned targetY = firstY;
        if (renderer->target == renderer->game)
            targetY = (UWORD)(renderer->gameOrigin + targetY) % downwellGameRingHeight;
        UBYTE* targetRow = renderer->target + targetY * downwellBytesPerPlaneLine;
        const UBYTE* source = data + (ULONG)(UWORD)(firstY-top)*(UWORD)planeBytes;
        if (planeBytes == 2) {
            /* One source word per plane row (the shards, gems and most
               small actors): it lands at shift s in the destination pair
               (base, base+1), and one 32-bit mask clips both words. The
               clip zeroes any word outside columns 0..23. */
            const int shift = left & 15;
            const int baseWord = (left - shift) / 16;
            const int from = clipLeft - baseWord * 16, to = clipRight - baseWord * 16;
            const ULONG clip = (from > 0 ? 0xffffffffUL >> from : 0xffffffffUL) &
                               (to < 32 ? ~(0xffffffffUL >> to) : 0xffffffffUL);
            const int pen = outputPen;
            for (y = firstY; y < lastY; ++y) {
                const UWORD a = readWord(source), b = readWord(source + sourcePlaneBytes);
                if (a | b) {
                    const ULONG mask = ((((ULONG)(UWORD)(a | b)) << 16) >> shift) & clip;
                    ULONG low, high;
                    if (pen >= 0) {
                        low = pen & 1 ? mask : 0; high = pen & 2 ? mask : 0;
                    } else {
                        low = (((ULONG)a << 16) >> shift) & mask;
                        high = (((ULONG)b << 16) >> shift) & mask;
                    }
                    if (mask >> 16) {
                        UBYTE* target = targetRow + baseWord * 2;
                        const UWORD m = (UWORD)(mask >> 16);
                        writeWord(target, (UWORD)((readWord(target) & (UWORD)~m) | (UWORD)(low >> 16)));
                        writeWord(target + destinationPlaneBytes,
                            (UWORD)((readWord(target + destinationPlaneBytes) & (UWORD)~m) | (UWORD)(high >> 16)));
                        if (blue) mergePlaneWord(target+2*destinationPlaneBytes,m,pen>=0&&(pen&4)?m:0);
                    }
                    if (mask & 0xffffu) {
                        UBYTE* target = targetRow + baseWord * 2 + 2;
                        const UWORD m = (UWORD)mask;
                        writeWord(target, (UWORD)((readWord(target) & (UWORD)~m) | (UWORD)low));
                        writeWord(target + destinationPlaneBytes,
                            (UWORD)((readWord(target + destinationPlaneBytes) & (UWORD)~m) | (UWORD)high));
                        if (blue) mergePlaneWord(target+2*destinationPlaneBytes,m,pen>=0&&(pen&4)?m:0);
                    }
                }
                source += 2; targetRow += downwellBytesPerPlaneLine;
                if (++targetY == targetHeight) {
                    targetY = 0;
                    targetRow = renderer->target;
                }
            }
            return;
        }
        if (planeBytes <= 4) {
            /* A source row is at most 32 bits: load each plane once and
               derive the (up to three) destination-aligned words with one
               shift each, instead of re-reading and re-aligning per word. */
            const int shift = left & 15;
            const int baseWord = (left - shift) / 16;
            const int k0 = firstWord - baseWord, k1 = lastWord - baseWord;
            for (y = firstY; y < lastY; ++y) {
                ULONG a, b;
                if (planeBytes == 4) {
                    a = readLong(source); b = readLong(source + sourcePlaneBytes);
                } else {
                    a = (ULONG)readWord(source) << 16;
                    b = (ULONG)readWord(source + sourcePlaneBytes) << 16;
                }
                if (a | b) {
                    UWORD lows[3], highs[3];
                    int k;
                    lows[0] = (UWORD)((UWORD)(a >> 16) >> shift);
                    lows[1] = (UWORD)(a >> shift);
                    lows[2] = (UWORD)((UWORD)a << (16 - shift));
                    highs[0] = (UWORD)((UWORD)(b >> 16) >> shift);
                    highs[1] = (UWORD)(b >> shift);
                    highs[2] = (UWORD)((UWORD)b << (16 - shift));
                    for (k = k0; k <= k1; ++k) {
                        UWORD low = lows[k], high = highs[k];
                        UWORD mask = low | high;
                        UBYTE* target = targetRow + (baseWord + k) * 2;
                        if (k == k0) mask &= firstMask;
                        if (k == k1) mask &= lastMask;
                        if (!mask) continue;
                        if (outputPen >= 0) { low = outputPen & 1 ? 0xffff : 0; high = outputPen & 2 ? 0xffff : 0; }
                        writeWord(target, (readWord(target) & (UWORD)~mask) | (low & mask));
                        writeWord(target+destinationPlaneBytes,
                            (readWord(target+destinationPlaneBytes) & (UWORD)~mask) | (high & mask));
                        if (blue) mergePlaneWord(target+2*destinationPlaneBytes,mask,outputPen>=0&&(outputPen&4)?mask:0);
                    }
                }
                source += planeBytes; targetRow += downwellBytesPerPlaneLine;
                if (++targetY == targetHeight) {
                    targetY = 0;
                    targetRow = renderer->target;
                }
            }
            return;
        }
        for (y = firstY; y < lastY; ++y) {
            int word;
            for (word = firstWord; word <= lastWord; ++word) {
                UWORD low = sourceSpanWord(source, planeBytes, word*16-left);
                UWORD high = sourceSpanWord(source+sourcePlaneBytes, planeBytes, word*16-left);
                UWORD mask = low | high;
                UBYTE* target = targetRow + word*2;
                if (word == firstWord) mask &= firstMask;
                if (word == lastWord) mask &= lastMask;
                if (!mask) continue;
                if (outputPen >= 0) { low = outputPen & 1 ? 0xffff : 0; high = outputPen & 2 ? 0xffff : 0; }
                writeWord(target, (readWord(target) & (UWORD)~mask) | (low & mask));
                writeWord(target+destinationPlaneBytes,
                    (readWord(target+destinationPlaneBytes) & (UWORD)~mask) | (high & mask));
                if (blue) mergePlaneWord(target+2*destinationPlaneBytes,mask,outputPen>=0&&(outputPen&4)?mask:0);
            }
            source += planeBytes; targetRow += downwellBytesPerPlaneLine;
            if (++targetY == targetHeight) {
                targetY = 0;
                targetRow = renderer->target;
            }
        }
        return;
    }
    for (y = firstY; y < lastY; ++y) {
        const ULONG sourcePlaneBytes = (ULONG)(UWORD)planeBytes * (UWORD)height;
        const UBYTE* source0 = data + (ULONG)(UWORD)(y - top) * (UWORD)planeBytes;
        const UBYTE* source1 = source0 + sourcePlaneBytes;
        unsigned targetY = (unsigned)y;
        ULONG rowOffset;
        int destinationByte;
        int firstByte = clipLeft >> 3;
        int lastByte = (clipRight - 1) >> 3;
        if (renderer->target == renderer->game)
            targetY = (UWORD)(renderer->gameOrigin + targetY) %
                      downwellGameRingHeight;
        rowOffset = targetY * downwellBytesPerPlaneLine;
        for (destinationByte = firstByte;
             destinationByte <= lastByte; ++destinationByte) {
            const int destinationX = destinationByte << 3;
            int firstBit = clipLeft - destinationX;
            int lastBit = clipRight - destinationX;
            UBYTE clipMask;
            UBYTE plane0;
            UBYTE plane1;
            UBYTE opaque;
            UBYTE* target0;
            UBYTE* target1;
            if (firstBit < 0) firstBit = 0;
            if (lastBit > 8) lastBit = 8;
            clipMask = spanMask(firstBit, lastBit);
            plane0 = sourceSpanByte(source0, planeBytes,
                                    destinationX - left);
            plane1 = sourceSpanByte(source1, planeBytes,
                                    destinationX - left);
            opaque = (UBYTE)((plane0 | plane1) & clipMask);
            if (outputPen >= 0) {
                plane0 = outputPen & 1 ? 0xff : 0;
                plane1 = outputPen & 2 ? 0xff : 0;
            }
            if (!opaque)
                continue;
            target0 = renderer->target + rowOffset + destinationByte;
            target1 = target0 + destinationPlaneBytes;
            *target0 = (UBYTE)((*target0 & (UBYTE)~opaque) |
                               (plane0 & opaque));
            *target1 = (UBYTE)((*target1 & (UBYTE)~opaque) |
                               (plane1 & opaque));
            if (blue) {
                UBYTE* target2 = target1 + destinationPlaneBytes;
                *target2 = (*target2 & (UBYTE)~opaque) | (outputPen>=0&&(outputPen&4)?opaque:0);
            }
        }
    }
}

static const UBYTE* findAsset(const UBYTE* pack, const UBYTE* packEnd,
                              UWORD sprite, UWORD frame) {
    const UBYTE* records;
    const ULONG wanted = ((ULONG)sprite << 16) | frame;
    ULONG count;
    ULONG first = 0;
    ULONG last;
    static struct { const UBYTE* pack; const UBYTE* end; ULONG key; const UBYTE* record; } cache[64];
    const unsigned slot = (sprite ^ (frame * 17u)) & 63u;
    if (packEnd - pack < 20 || readLong(pack) != 0x44574150UL ||
        readWord(pack + 4) != 2)
        return 0;
    count = readLong(pack + 8);
    records = pack + readWord(pack + 6);
    if (records < pack || records + count * 24 > packEnd)
        return 0;
    /* A selected artwork bank may be replaced in place, even at equal size.
       A matching address/key alone does not identify the new directory slot.
       Keep the cache enabled in host tests so this target path is exercised. */
    if (cache[slot].pack == pack && cache[slot].end == packEnd && cache[slot].key == wanted &&
        cache[slot].record >= records && cache[slot].record < records + count * 24 &&
        readLong(cache[slot].record) == wanted)
        return cache[slot].record;
    last = count;
    while (first < last) {
        const ULONG middle = first + (last - first) / 2;
        const UBYTE* record = records + middle * 24;
        const ULONG key = readLong(record);
        if (key < wanted)
            first = middle + 1;
        else if (key > wanted)
            last = middle;
        else {
            cache[slot].pack = pack;
            cache[slot].end = packEnd;
            cache[slot].key = wanted;
            cache[slot].record = record;
            return record;
        }
    }
    return 0;
}

void amigaRendererInit(AmigaRenderer* renderer, UBYTE* game, UBYTE* hud) {
    renderer->game = game;
    renderer->hud = hud;
    renderer->gameOrigin = 0;
    renderer->blitterEnabled = 0;
    renderer->gameHasBluePlane = 0;
    amigaRendererClearClipRect(renderer);
}

void amigaRendererSetGameOrigin(AmigaRenderer* renderer, unsigned origin) {
    /* Every caller passes a ring origin (<320); the reduction is defensive. */
    renderer->gameOrigin = (UWORD)origin % downwellGameRingHeight;
}

void amigaRendererEnableBlitter(AmigaRenderer* renderer) {
    renderer->blitterEnabled = 1;
}

void amigaRendererClear(AmigaRenderer* renderer, unsigned pen) {
    ULONG index;
    UBYTE* savedTarget = renderer->target;
    int savedX = renderer->clipX;
    int savedY = renderer->clipY;
    int savedWidth = renderer->clipWidth;
    int savedHeight = renderer->clipHeight;
    if (renderer->blitterEnabled && pen == 0 &&
        amigaBlitterClearPlanar(renderer->game, downwellGameRingHeight, renderer->gameHasBluePlane ? 3 : 2) &&
        amigaBlitterClearPlanar(renderer->hud, downwellDisplayHeight, 2))
        return;
    for (index = 0; index < downwellGameRingPlaneBytes; ++index) {
        renderer->game[index] = (pen & 1u) ? 0xff : 0;
        renderer->game[downwellGameRingPlaneBytes + index] =
            (pen & 2u) ? 0xff : 0;
    }
    for (index = 0; index < downwellLayerBytes; ++index)
        renderer->hud[index] = 0;
    if (renderer->gameHasBluePlane)
        memset(renderer->game+downwellGameRingBytes,pen&4u?0xff:0,downwellGameRingPlaneBytes);
    renderer->target = savedTarget;
    renderer->clipX = savedX;
    renderer->clipY = savedY;
    renderer->clipWidth = savedWidth;
    renderer->clipHeight = savedHeight;
}

void amigaRendererClearGameRows(AmigaRenderer* renderer,
                                int firstY, int height, unsigned pen) {
    int y;
    const UBYTE low = (pen & 1u) ? 0xff : 0;
    const UBYTE high = (pen & 2u) ? 0xff : 0;
    const unsigned planes = renderer->gameHasBluePlane ? 3 : 2;
    if (firstY < 0) { height += firstY; firstY = 0; }
    if (firstY + height > downwellDisplayHeight)
        height = downwellDisplayHeight - firstY;
    if (height <= 0) return;
    if (renderer->blitterEnabled && pen == 0) {
        unsigned row = (UWORD)(renderer->gameOrigin + (unsigned)firstY) % downwellGameRingHeight;
        unsigned count = (unsigned)height;
        unsigned first = count;
        unsigned plane;
        if (first > downwellGameRingHeight - row) first = downwellGameRingHeight - row;
        for (plane = 0; plane < planes; ++plane) {
            UBYTE* base = renderer->game + plane * downwellGameRingPlaneBytes;
            if (!amigaBlitterClearPlanar(base + row * downwellBytesPerPlaneLine, first, 1))
                break;
            if (first < count && !amigaBlitterClearPlanar(base, count - first, 1))
                break;
        }
        if (plane == planes) return;
    }
    for (y = firstY; y < firstY + height; ++y) {
        unsigned physicalY;
        ULONG offset;
        int byte;
        if (y < 0 || y >= downwellDisplayHeight)
            continue;
        physicalY = (UWORD)(renderer->gameOrigin + (unsigned)y) %
                    downwellGameRingHeight;
        offset = physicalY * downwellBytesPerPlaneLine;
        for (byte = 0; byte < downwellBytesPerPlaneLine; ++byte) {
            renderer->game[offset + byte] = low;
            renderer->game[downwellGameRingPlaneBytes + offset + byte] = high;
        }
        if (renderer->gameHasBluePlane)
            memset(renderer->game+downwellGameRingBytes+offset,pen&4u?0xff:0,downwellBytesPerPlaneLine);
    }
}

void amigaRendererSetClipRect(AmigaRenderer* renderer,
                              int x, int y, int width, int height) {
    renderer->target = renderer->game;
    renderer->clipX = x;
    renderer->clipY = y;
    renderer->clipWidth = width;
    renderer->clipHeight = height;
}

void amigaRendererClearClipRect(AmigaRenderer* renderer) {
    renderer->target = renderer->hud;
    renderer->clipX = 0;
    renderer->clipY = 0;
    renderer->clipWidth = downwellVisibleWidth;
    renderer->clipHeight = downwellDisplayHeight;
}

void amigaRendererFillRect(AmigaRenderer* renderer,
                           int x, int y, int width, int height,
                           unsigned pen) {
    int left = x;
    int top = y;
    int right = x + width;
    int bottom = y + height;
    int py;
    ULONG destinationPlaneBytes;
    if (left < renderer->clipX) left = renderer->clipX;
    if (top < renderer->clipY) top = renderer->clipY;
    if (right > renderer->clipX + renderer->clipWidth)
        right = renderer->clipX + renderer->clipWidth;
    if (bottom > renderer->clipY + renderer->clipHeight)
        bottom = renderer->clipY + renderer->clipHeight;
    if (left < 0) left = 0;
    if (top < 0) top = 0;
    if (right > downwellVisibleWidth) right = downwellVisibleWidth;
    if (bottom > downwellDisplayHeight) bottom = downwellDisplayHeight;
    if (left >= right || top >= bottom)
        return;
    if (renderer->target == renderer->hud && right-left <= 96 &&
        (!renderer->blitterEnabled || bottom-top <= 32)) {
        const int firstWord = left >> 4, lastWord = (right-1) >> 4;
        const UWORD firstMask = (UWORD)(0xffffu >> (left & 15));
        const UWORD lastMask = (UWORD)(0xffffu << (15 - ((right-1) & 15)));
        const UWORD low = pen & 1 ? 0xffff : 0, high = pen & 2 ? 0xffff : 0;
        UBYTE* row = renderer->hud + top*downwellBytesPerPlaneLine;
        for (py = top; py < bottom; ++py) {
            int word;
            for (word = firstWord; word <= lastWord; ++word) {
                UWORD mask = 0xffff;
                UBYTE* target = row + word*2;
                if (word == firstWord) mask &= firstMask;
                if (word == lastWord) mask &= lastMask;
                if (mask == 0xffff) { writeWord(target, low); writeWord(target+downwellPlaneBytes, high); }
                else {
                    writeWord(target, (readWord(target) & (UWORD)~mask) | (low & mask));
                    writeWord(target+downwellPlaneBytes,
                        (readWord(target+downwellPlaneBytes) & (UWORD)~mask) | (high & mask));
                }
            }
            row += downwellBytesPerPlaneLine;
        }
        return;
    }
    if (renderer->blitterEnabled && renderer->target == renderer->hud &&
        amigaBlitterSolidRect(renderer->hud, downwellDisplayHeight,
                             left, top, right - left, bottom - top, pen, 2)) return;
    /* A3.3: large game-ring fills (the damage spark's and the dither band's
       black backing) by blitter in every plane, split at the ring wrap. */
    if (renderer->blitterEnabled && renderer->target == renderer->game &&
        right - left >= 32 && bottom - top >= 16) {
        const UWORD planes = (UWORD)(drawsBluePlane(renderer) ? 3 : 2);
        unsigned ringY = (UWORD)(renderer->gameOrigin + top) % downwellGameRingHeight;
        int remaining = bottom - top, done = 1;
        while (remaining > 0 && done) {
            const int room = (int)(downwellGameRingHeight - ringY);
            const int count = remaining < room ? remaining : room;
            done = amigaBlitterSolidRect(renderer->game, downwellGameRingHeight, (UWORD)left,
                (UWORD)ringY, (UWORD)(right - left), (UWORD)count, (UWORD)pen, planes);
            remaining -= count;
            ringY = 0;
        }
        if (done) return;
    }
    destinationPlaneBytes = renderer->target == renderer->game
                                ? downwellGameRingPlaneBytes
                                : downwellPlaneBytes;
    {
    const int firstByte = left >> 3;
    const int lastByte = (right - 1) >> 3;
    const UBYTE firstMask = (UBYTE)(0xffu >> (left & 7));
    const UBYTE lastMask = (UBYTE)(0xffu << (7 - ((right - 1) & 7)));
    const UBYTE low = (pen & 1) ? 0xff : 0;
    const UBYTE high = (pen & 2) ? 0xff : 0;
    const int blue = drawsBluePlane(renderer);
    for (py = top; py < bottom; ++py) {
        unsigned targetY = (unsigned)py;
        ULONG rowOffset;
        int destinationByte;
        if (renderer->target == renderer->game)
            targetY = (UWORD)(renderer->gameOrigin + targetY) %
                      downwellGameRingHeight;
        rowOffset = targetY * downwellBytesPerPlaneLine;
        for (destinationByte = firstByte;
             destinationByte <= lastByte; ++destinationByte) {
            UBYTE mask = 0xff;
            UBYTE* target0;
            UBYTE* target1;
            if (destinationByte == firstByte) mask &= firstMask;
            if (destinationByte == lastByte) mask &= lastMask;
            target0 = renderer->target + rowOffset + destinationByte;
            target1 = target0 + destinationPlaneBytes;
            *target0 = (UBYTE)((*target0 & (UBYTE)~mask) |
                               (low & mask));
            *target1 = (UBYTE)((*target1 & (UBYTE)~mask) |
                               (high & mask));
            if (blue) {
                UBYTE* target2 = target1 + destinationPlaneBytes;
                *target2 = (*target2 & (UBYTE)~mask) | (pen&4?mask:0);
            }
        }
    }
    }
}

typedef struct CircleSpans {
    UBYTE* game;
    unsigned origin;
    int clipLeft, clipRight, clipTop, clipBottom, blue;
    UWORD low, high, third;
} CircleSpans;

static void fillCircleSpan(const CircleSpans* c, int y, int left, int right) {
    UBYTE* row;
    int word, lastWord;
    UWORD firstMask, lastMask;
    if (y < c->clipTop || y >= c->clipBottom) return;
    if (left < c->clipLeft) left = c->clipLeft;
    if (right > c->clipRight) right = c->clipRight;
    if (left >= right) return;
    row = c->game + (ULONG)((UWORD)(c->origin + (unsigned)y) % downwellGameRingHeight) *
        downwellBytesPerPlaneLine;
    word = left >> 4;
    lastWord = (right - 1) >> 4;
    firstMask = (UWORD)(0xffffu >> (left & 15));
    lastMask = (UWORD)(0xffffu << (15 - ((right - 1) & 15)));
    for (; word <= lastWord; firstMask = 0xffff, ++word) {
        UBYTE* target = row + word * 2;
        const UWORD mask = word == lastWord ? (UWORD)(firstMask & lastMask) : firstMask;
        writeWord(target, (UWORD)((readWord(target) & (UWORD)~mask) | (c->low & mask)));
        target += downwellGameRingPlaneBytes;
        writeWord(target, (UWORD)((readWord(target) & (UWORD)~mask) | (c->high & mask)));
        if (c->blue) {
            target += downwellGameRingPlaneBytes;
            writeWord(target, (UWORD)((readWord(target) & (UWORD)~mask) | (c->third & mask)));
        }
    }
}

void amigaRendererFillCircle(AmigaRenderer* renderer, int x, int y,
                             unsigned radius16, unsigned pen) {
    const int radius = (int)(radius16 >> 4);
    const int limit = (int)(radius16 * radius16);
    int span = radius, dy;
    CircleSpans c;
    if (renderer->target != renderer->game) {
        /* Reference shape: one rectangle per row. */
        amigaRendererFillRect(renderer, x - span, y, 2 * span + 1, 1, pen);
        for (dy = 1; dy <= radius; ++dy) {
            while (256 * (span * span + dy * dy) > limit) --span;
            amigaRendererFillRect(renderer, x - span, y - dy, 2 * span + 1, 1, pen);
            amigaRendererFillRect(renderer, x - span, y + dy, 2 * span + 1, 1, pen);
        }
        return;
    }
    c.game = renderer->game;
    c.origin = renderer->gameOrigin;
    c.clipLeft = renderer->clipX < 0 ? 0 : renderer->clipX;
    c.clipRight = renderer->clipX + renderer->clipWidth;
    if (c.clipRight > downwellVisibleWidth) c.clipRight = downwellVisibleWidth;
    c.clipTop = renderer->clipY < 0 ? 0 : renderer->clipY;
    c.clipBottom = renderer->clipY + renderer->clipHeight;
    if (c.clipBottom > downwellDisplayHeight) c.clipBottom = downwellDisplayHeight;
    if (c.clipLeft >= c.clipRight || c.clipTop >= c.clipBottom ||
        y + radius < c.clipTop || y - radius >= c.clipBottom) return;
    c.blue = drawsBluePlane(renderer);
    c.low = (pen & 1) ? 0xffff : 0;
    c.high = (pen & 2) ? 0xffff : 0;
    c.third = (pen & 4) ? 0xffff : 0;
    fillCircleSpan(&c, y, x - span, x + span + 1);
    for (dy = 1; dy <= radius; ++dy) {
        while (256 * (span * span + dy * dy) > limit) --span;
        fillCircleSpan(&c, y - dy, x - span, x + span + 1);
        fillCircleSpan(&c, y + dy, x - span, x + span + 1);
    }
}

void amigaRendererCacheHudColumns(UWORD* cache, const UBYTE* source, unsigned firstWord, unsigned words) {
    unsigned y, plane, word;
    for (y = 0; y < downwellDisplayHeight; ++y)
        for (plane = 0; plane < 2; ++plane)
            for (word = 0; word < words; ++word)
                *cache++ = readWord(source + plane*downwellPlaneBytes + y*downwellBytesPerPlaneLine + (firstWord+word)*2);
}

void amigaRendererApplyHudColumns(AmigaRenderer* renderer, const UWORD* cache,
    unsigned firstWord, unsigned words, int shiftY, int top, int bottom, int masked) {
    int y, word, i, active = 0;
    UWORD clips[4];
    unsigned char used[4]; /* the words a clip admits: an empty one costs nothing per row */
    const UWORD* source;
    UBYTE* targetRow;
    if (words > 4) return;
    if (top < renderer->clipY) top = renderer->clipY;
    if (bottom > renderer->clipY + renderer->clipHeight) bottom = renderer->clipY + renderer->clipHeight;
    if (top < shiftY) top = shiftY;
    if (bottom > downwellDisplayHeight) bottom = downwellDisplayHeight;
    if (bottom > downwellDisplayHeight + shiftY) bottom = downwellDisplayHeight + shiftY;
    if (top < 0) top = 0;
    for (word = 0; word < (int)words; ++word) {
        const int x = (firstWord+word)*16;
        int left = renderer->clipX > x ? renderer->clipX-x : 0;
        int right = renderer->clipX+renderer->clipWidth-x;
        if (right > 16) right = 16;
        clips[word] = left >= right || x >= downwellVisibleWidth ? 0 :
            (UWORD)((0xffffu >> left) & (0xffffu << (16-right)));
        if (clips[word]) used[active++] = (unsigned char)word;
    }
    if (!active) return;
    source = cache + (ULONG)(UWORD)(top-shiftY)*(UWORD)(words*2); /* <284 and <=8 whenever a row is written */
    targetRow = renderer->hud + top*downwellBytesPerPlaneLine + firstWord*2;
    for (y = top; y < bottom; ++y) {
        for (i = 0; i < active; ++i) {
            UWORD mask;
            UBYTE* target;
            word = used[i];
            mask = clips[word];
            if (masked) mask &= source[word] | source[words+word];
            if (!mask) continue;
            target = targetRow + word*2;
            if (mask == 0xffff) {
                writeWord(target, source[word]); writeWord(target+downwellPlaneBytes, source[words+word]);
            } else {
                writeWord(target, (readWord(target) & (UWORD)~mask) | (source[word] & mask));
                target += downwellPlaneBytes;
                writeWord(target, (readWord(target) & (UWORD)~mask) | (source[words+word] & mask));
            }
        }
        source += words*2; targetRow += downwellBytesPerPlaneLine;
    }
}

void amigaRendererFillHudWordColumn(UBYTE* hud, unsigned word, unsigned top,
                                    unsigned bottom, UWORD mask, UWORD low, UWORD high) {
    UBYTE* target;
    if (word >= downwellBytesPerPlaneLine/2 || top >= bottom || bottom > downwellDisplayHeight) return;
    target = hud + top*downwellBytesPerPlaneLine + word*2;
    low &= mask; high &= mask;
    for (; top < bottom; ++top) {
        writeWord(target, (readWord(target) & (UWORD)~mask) | low);
        writeWord(target+downwellPlaneBytes,
                  (readWord(target+downwellPlaneBytes) & (UWORD)~mask) | high);
        target += downwellBytesPerPlaneLine;
    }
}

unsigned amigaRendererCopyHudWords(UBYTE* destination, const UBYTE* source,
                                    int left, int top, int right, int bottom, int changedOnly) {
    unsigned writes = 0, plane;
    int y;
    if (left < 0) left = 0;
    if (right > downwellVisibleWidth) right = downwellVisibleWidth;
    if (top < 0) top = 0;
    if (bottom > downwellDisplayHeight) bottom = downwellDisplayHeight;
    if (left >= right || top >= bottom) return 0;
    left >>= 4; right = (right+15) >> 4;
    if (changedOnly && right-left == 1) {
        /* Gauge interiors occupy one word. Walk both planes together without
           a per-row width loop, still never writing an unchanged plane. */
        const ULONG start = top*downwellBytesPerPlaneLine + left*2;
        UBYTE* target = destination + start;
        const UBYTE* input = source + start;
        for (y = top; y < bottom; ++y) {
            const UWORD low = readWord(input);
            const UWORD high = readWord(input+downwellPlaneBytes);
            if (readWord(target) != low) { writeWord(target, low); ++writes; }
            if (readWord(target+downwellPlaneBytes) != high) {
                writeWord(target+downwellPlaneBytes, high); ++writes;
            }
            target += downwellBytesPerPlaneLine; input += downwellBytesPerPlaneLine;
        }
        return writes;
    }
    for (plane = 0; plane < 2; ++plane) {
        const ULONG start = plane*downwellPlaneBytes + top*downwellBytesPerPlaneLine + left*2;
        UBYTE* target = destination + start;
        const UBYTE* input = source + start;
        for (y = top; y < bottom; ++y) {
            int word;
            for (word = 0; word < right-left; ++word) {
                const UWORD value = readWord(input + word*2);
                if (!changedOnly || readWord(target + word*2) != value) {
                    writeWord(target + word*2, value); ++writes;
                }
            }
            target += downwellBytesPerPlaneLine; input += downwellBytesPerPlaneLine;
        }
    }
    return writes;
}

unsigned amigaRendererPublishHudColumn(UBYTE* destination, UBYTE* working,
    const UWORD* overlay, unsigned word, int top, int bottom, int shiftY, UWORD clip) {
    unsigned writes = 0;
    UBYTE* target;
    UBYTE* input;
    const UWORD* source;
    int first = top > shiftY ? top : shiftY;
    int last = bottom < downwellDisplayHeight+shiftY ? bottom : downwellDisplayHeight+shiftY;
    int y;
    if (word >= downwellVisibleWidth / 16 || top < 0 ||
        bottom > downwellDisplayHeight || top >= bottom) return 0;
    if (first >= last)
        return amigaRendererCopyHudWords(destination, working, word*16, top, word*16+16, bottom, 1);
    if (first > top) writes += amigaRendererCopyHudWords(destination, working,
        word*16, top, word*16+16, first, 1);
    if (last < bottom) writes += amigaRendererCopyHudWords(destination, working,
        word*16, last, word*16+16, bottom, 1);
    target = destination + first*downwellBytesPerPlaneLine + word*2;
    input = working + first*downwellBytesPerPlaneLine + word*2;
    source = overlay + (first-shiftY)*2;
    for (y = first; y < last; ++y) {
        UWORD low = readWord(input), high = readWord(input+downwellPlaneBytes);
        {
            const UWORD a = source[0], b = source[1];
            const UWORD mask = (a | b) & clip;
            if (mask) {
                low = (low & (UWORD)~mask) | (a & mask);
                high = (high & (UWORD)~mask) | (b & mask);
                writeWord(input, low);
                writeWord(input+downwellPlaneBytes, high);
            }
        }
        if (readWord(target) != low) { writeWord(target, low); ++writes; }
        if (readWord(target+downwellPlaneBytes) != high) {
            writeWord(target+downwellPlaneBytes, high); ++writes;
        }
        input += downwellBytesPerPlaneLine;
        target += downwellBytesPerPlaneLine;
        source += 2;
    }
    return writes;
}

unsigned amigaRendererPublishHudBlockedColumn(UBYTE* destination, UBYTE* working,
    const AmigaHudBlockedColumn* overlay, unsigned word, int top, int bottom,
    int shiftY, UWORD clip) {
    unsigned writes = 0;
    int first = top > shiftY ? top : shiftY;
    int last = bottom < downwellDisplayHeight+shiftY ? bottom : downwellDisplayHeight+shiftY;
    int y;
    UBYTE *target, *input;
    if (word >= downwellVisibleWidth/16 || top < 0 ||
        bottom > downwellDisplayHeight || top >= bottom) return 0;
    if (first >= last)
        return amigaRendererCopyHudWords(destination, working, word*16, top, word*16+16, bottom, 1);
    if (first > top) writes += amigaRendererCopyHudWords(destination, working,
        word*16, top, word*16+16, first, 1);
    if (last < bottom) writes += amigaRendererCopyHudWords(destination, working,
        word*16, last, word*16+16, bottom, 1);
    target = destination + first*downwellBytesPerPlaneLine + word*2;
    input = working + first*downwellBytesPerPlaneLine + word*2;
    y = first;
    while (y < last) {
        const unsigned sourceY = y-shiftY, row = sourceY & 7;
        const unsigned block = overlay->indices[sourceY >> 3];
        const UWORD* source = overlay->blocks + block*16 + row*2;
        int end = y+8-row;
        if (end > last) end = last;
        if (!block) {
            // Dictionary block zero is wholly transparent. Publish backing
            // without reading/compositing eight known-empty overlay rows.
            for (; y < end; ++y) {
                const UWORD low = readWord(input), high = readWord(input+downwellPlaneBytes);
                if (readWord(target) != low) { writeWord(target, low); ++writes; }
                if (readWord(target+downwellPlaneBytes) != high) {
                    writeWord(target+downwellPlaneBytes, high); ++writes;
                }
                target += downwellBytesPerPlaneLine; input += downwellBytesPerPlaneLine;
            }
            continue;
        }
        for (; y < end; ++y) {
            UWORD low = readWord(input), high = readWord(input+downwellPlaneBytes);
            const UWORD a = source[0], b = source[1], mask = (a|b) & clip;
            if (mask) {
                low = (low & (UWORD)~mask) | (a & mask);
                high = (high & (UWORD)~mask) | (b & mask);
                writeWord(input, low); writeWord(input+downwellPlaneBytes, high);
            }
            if (readWord(target) != low) { writeWord(target, low); ++writes; }
            if (readWord(target+downwellPlaneBytes) != high) {
                writeWord(target+downwellPlaneBytes, high); ++writes;
            }
            target += downwellBytesPerPlaneLine; input += downwellBytesPerPlaneLine; source += 2;
        }
    }
    return writes;
}

void amigaRendererApplyHudBlockedColumn(AmigaRenderer* renderer, const AmigaHudBlockedColumn* overlay,
    unsigned word, int shiftY, int top, int bottom) {
    const int x = word*16;
    int left = renderer->clipX > x ? renderer->clipX-x : 0;
    int right = renderer->clipX+renderer->clipWidth-x;
    int y;
    UWORD clip;
    UBYTE* target;
    if (right > 16) right = 16;
    if (left >= right || x >= downwellVisibleWidth) return;
    clip = (UWORD)((0xffffu >> left) & (0xffffu << (16-right)));
    if (top < renderer->clipY) top = renderer->clipY;
    if (bottom > renderer->clipY+renderer->clipHeight) bottom = renderer->clipY+renderer->clipHeight;
    if (top < shiftY) top = shiftY;
    if (top < 0) top = 0;
    if (bottom > downwellDisplayHeight) bottom = downwellDisplayHeight;
    if (bottom > downwellDisplayHeight+shiftY) bottom = downwellDisplayHeight+shiftY;
    if (top >= bottom) return;
    target = renderer->hud + top*downwellBytesPerPlaneLine + word*2;
    y = top;
    while (y < bottom) {
        const unsigned sourceY = y-shiftY, row = sourceY & 7;
        const unsigned block = overlay->indices[sourceY >> 3];
        const UWORD* source = overlay->blocks + block*16 + row*2;
        int end = y+8-row;
        if (end > bottom) end = bottom;
        if (!block) {
            target += (end-y)*downwellBytesPerPlaneLine;
            y = end;
            continue;
        }
        for (; y < end; ++y) {
            const UWORD a = source[0], b = source[1], mask = (a|b) & clip;
            if (mask) {
                writeWord(target, (readWord(target) & (UWORD)~mask) | (a & mask));
                writeWord(target+downwellPlaneBytes,
                    (readWord(target+downwellPlaneBytes) & (UWORD)~mask) | (b & mask));
            }
            target += downwellBytesPerPlaneLine; source += 2;
        }
    }
}

int amigaRendererBindTerrainBatch(AmigaTerrainBatch* batch, const UBYTE* pack,
    const UBYTE* end, UBYTE* scratch, unsigned bytes) {
    return amigaRendererBindTerrainBatchSprite(batch,pack,end,scratch,bytes,51);
}

/* The area's wall tile (C1.1): 51 in the caverns, 74 in the catacombs, both
   26 frames of 16x16 at origin 8,8. */
int amigaRendererBindTerrainBatchSprite(AmigaTerrainBatch* batch, const UBYTE* pack,
    const UBYTE* end, UBYTE* scratch, unsigned bytes, UWORD sprite) {
    unsigned frame;
    batch->scratch=0; batch->active=0;
    if (!scratch || bytes<downwellTerrainBatchBytes) return 0;
    for(frame=0; frame<26; ++frame) {
        const UBYTE* record=findAsset(pack,end,sprite,frame);
        ULONG offset;
        if(!record || readWord(record+4)!=8 || readWord(record+6)!=8 ||
            readWord(record+8)!=16 || readWord(record+10)!=16 ||
            readWord(record+12)!=16 || readWord(record+14)!=3) return 0;
        offset=readLong(record+16);
        if(offset>(ULONG)(end-pack) || (ULONG)(end-pack)-offset<64) return 0;
        batch->tiles[frame]=pack+offset;
    }
    batch->scratch=scratch;
    return 1;
}

static void resetTerrainBatch(AmigaTerrainBatch* batch) {
    if(batch->bottom>batch->top)memset(batch->scratch+2*downwellTerrainBatchPlane+
        batch->top*downwellTerrainBatchStride,0,(batch->bottom-batch->top)*downwellTerrainBatchStride);
    memset(batch->occupied,0,sizeof batch->occupied);
}

void amigaRendererBeginTerrainBatch(AmigaTerrainBatch* batch, AmigaRenderer* renderer,
    int viewX, int viewY) {
    unsigned row;
    batch->renderer=renderer;
    batch->phaseX=(downwellPlayfieldX-viewX-8)&15;
    batch->phaseY=(-viewY-8)&15;
    batch->active=0; /* Scratch is initialized only when the first tile arrives. */
    batch->left=renderer->clipX>0?renderer->clipX:0;
    batch->right=renderer->clipX+renderer->clipWidth;
    if(batch->right>downwellVisibleWidth)batch->right=downwellVisibleWidth;
    batch->top=renderer->clipY>0?renderer->clipY:0;
    batch->bottom=renderer->clipY+renderer->clipHeight;
    if(batch->bottom>downwellDisplayHeight)batch->bottom=downwellDisplayHeight;
    if(!batch->scratch || batch->left>=batch->right || batch->top>=batch->bottom){
        batch->firstColumn=1;batch->lastColumn=0;
        for(row=0;row<20;++row)batch->rows[row].count=0;
        return;
    }
    batch->firstColumn=(batch->left+16-batch->phaseX)/16;
    batch->lastColumn=(batch->right+15-batch->phaseX)/16;
    for(row=0;row<20;++row){
        const int tileTop=(int)row*16-16+batch->phaseY;
        const int top=tileTop>batch->top?tileTop:batch->top;
        const int bottom=tileTop+16<batch->bottom?tileTop+16:batch->bottom;
        batch->rows[row].count=bottom>top?(unsigned)(bottom-top):0;
        if(bottom>top){
            batch->rows[row].destination=batch->scratch+top*downwellTerrainBatchStride;
            batch->rows[row].sourceOffset=(top-tileTop)*2;
        }
    }
}

int amigaRendererBatchTerrainTile(AmigaTerrainBatch* batch,unsigned frame,int x,int y) {
    const int left=x-8, top=y-8;
    int column,row,duplicate;
    unsigned count;
    UBYTE* target;
    const UBYTE* source;
    if(!batch->scratch || frame>=26 || (left&15)!=batch->phaseX ||
        (top&15)!=batch->phaseY) return 0;
    column=(left+16-batch->phaseX)>>4;
    row=(top+16-batch->phaseY)>>4;
    if(column<batch->firstColumn || column>batch->lastColumn || row<0 || row>=20)return 1;
    count=batch->rows[row].count;
    if(!count)return 1;
    if(!batch->active){resetTerrainBatch(batch);batch->active=1;}
    duplicate=(batch->occupied[row]&(1UL<<column))!=0;
    if(duplicate && batch->lastFrame[row][column]==frame)return 1;
    batch->occupied[row]|=1UL<<column;
    batch->lastFrame[row][column]=frame;
    source=batch->tiles[frame]+batch->rows[row].sourceOffset;
    target=batch->rows[row].destination+column*2;
    while(count--){
        const UWORD low=readWord(source),high=readWord(source+32),mask=low|high;
        if(duplicate){
            writeWord(target,(readWord(target)&(UWORD)~mask)|low);
            writeWord(target+downwellTerrainBatchPlane,
                (readWord(target+downwellTerrainBatchPlane)&(UWORD)~mask)|high);
            writeWord(target+2*downwellTerrainBatchPlane,
                readWord(target+2*downwellTerrainBatchPlane)|mask);
        }else{
            writeWord(target,low);writeWord(target+downwellTerrainBatchPlane,high);
            writeWord(target+2*downwellTerrainBatchPlane,mask);
        }
        source+=2;target+=downwellTerrainBatchStride;
    }
    return 1;
}

void amigaRendererFlushTerrainBatch(AmigaTerrainBatch* batch) {
    AmigaRenderer* r=batch->renderer;
    int y,height;
    unsigned physical, targetHeight;
    if(!batch->active)return;
    y=batch->top;
    targetHeight=r->target==r->game?downwellGameRingHeight:downwellDisplayHeight;
    physical=(r->target==r->game?r->gameOrigin:0)+(unsigned)y;
    if(physical>=targetHeight)physical-=targetHeight;
    while(y<batch->bottom){
        height=batch->bottom-y;
        if(height>(int)(targetHeight-physical))height=targetHeight-physical;
        if(!r->blitterEnabled || !amigaBlitterDrawPlanarMasked(batch->scratch,
            batch->scratch+2*downwellTerrainBatchPlane,416,downwellDisplayHeight,416,
            r->target,targetHeight,batch->left,physical,
            batch->left+16-batch->phaseX,y,batch->right-batch->left,height,-1,2)) {
            int row,column;
            const int first=(batch->left+16-batch->phaseX)/16;
            const int last=(batch->right+15-batch->phaseX)/16;
            for(row=y;row<y+height;++row)
                for(column=first;column<=last;++column){
                    const UBYTE* s=batch->scratch+row*downwellTerrainBatchStride+column*2;
                    amigaRendererDrawPlanarWord(r,column*16-16+batch->phaseX,row,
                        readWord(s+2*downwellTerrainBatchPlane),readWord(s),
                        readWord(s+downwellTerrainBatchPlane));
                }
        }
        y+=height;physical=0;
    }
    batch->active=0;
}

/* A native occupancy row is already clipped and on the tile lattice. Resolve
   adjacency and paint the row together, not four generic queries and another
   geometry/clipping dispatch for each cell. Bit zero is the left halo. */
void amigaRendererBatchTerrainWallRow(AmigaTerrainBatch* batch,int x,int y,
    ULONG above,ULONG middle,ULONG below,unsigned columns) {
    const unsigned row=(y+8-batch->phaseY)>>4;
    unsigned column=(x+8-batch->phaseX)>>4;
    unsigned cell;
    if(!batch->scratch || row>=20 || !batch->rows[row].count)return;
    for(cell=0;cell<columns;++cell,++column){
        const ULONG bit=2UL<<cell;
        unsigned frame,count;
        const UBYTE* source;
        UBYTE* destination;
        if(!(middle&bit))continue;
        if(column>=26 || column<(unsigned)batch->firstColumn || column>(unsigned)batch->lastColumn)continue;
        if(!batch->active){resetTerrainBatch(batch);batch->active=1;}
        frame=((above&bit)?1:0)|((middle&(bit<<1))?2:0)|
              ((below&bit)?4:0)|((middle&(bit>>1))?8:0);
        source=batch->tiles[frame]+batch->rows[row].sourceOffset;
        destination=batch->rows[row].destination+column*2;
        count=batch->rows[row].count;
        batch->occupied[row]|=1UL<<column;
        batch->lastFrame[row][column]=frame;
        while(count--){
            const UWORD low=readWord(source),high=readWord(source+32);
            writeWord(destination,low);
            writeWord(destination+downwellTerrainBatchPlane,high);
            writeWord(destination+2*downwellTerrainBatchPlane,low|high);
            source+=2;destination+=downwellTerrainBatchStride;
        }
    }
}

int amigaRendererPrepareDamageGlyphs(AmigaDamageGlyphs* glyphs, const UBYTE* pack,
                                     const UBYTE* end) {
    unsigned digit;
    for (digit = 0; digit < 11; ++digit)
        if (!amigaRendererPrepareGlyphRows(glyphs->rows[digit], pack, end, (UWORD)(65100 + digit)))
            return 0;
    return 1;
}

int amigaRendererPrepareGlyphRows(UBYTE rows[10], const UBYTE* pack, const UBYTE* end, UWORD sprite) {
    const UBYTE* record = findAsset(pack, end, sprite, 0);
    const UBYTE* data;
    ULONG offset;
    unsigned row;
    if (!record || readWord(record+4) != 4 || readWord(record+6) ||
        readWord(record+8) != 8 || readWord(record+10) != 10 ||
        readWord(record+12) != 16) return 0;
    offset = readLong(record+16);
    if (offset > (ULONG)(end-pack) || (ULONG)(end-pack)-offset < 40) return 0;
    data = pack + offset;
    for (row = 0; row < 10; ++row)
        rows[row] = data[row*2] | data[20+row*2];
    return 1;
}

/* scrDrawBorderTextBlack for one 8x10 glyph of origin (4,0): its four pen-0
   neighbours, then the glyph in pen. All outline passes share pen 0 and the
   fill comes last, so their union written once is the same picture. One word
   spans x-5 .. x+10; rows y-1 .. y+10. */
void amigaRendererDrawBorderGlyph(AmigaRenderer* renderer, const UBYTE rows[10],
                                  int x, int y, unsigned pen) {
    /* amigaRendererDrawTextWordsPen for this one-word, 12-row shape, with
       the outline built per row in registers: the word at x-5 lands at
       shift s in the destination pair (base, base+1); one 32-bit clip mask
       covers the clip rectangle's columns. */
    const int originX = x - 5, originY = y - 1;
    int left = renderer->clipX > 0 ? renderer->clipX : 0, right = renderer->clipX + renderer->clipWidth;
    int top = renderer->clipY > 0 ? renderer->clipY : 0, bottom = renderer->clipY + renderer->clipHeight;
    int base, shift, row, endRow;
    unsigned physical, ringHeight;
    ULONG planeBytes, clip;
    UBYTE* dest;
    const UWORD low = (UWORD)(pen & 1u ? 0xffffu : 0), high = (UWORD)(pen & 2u ? 0xffffu : 0);
    const int blue = drawsBluePlane(renderer);
    if (right > downwellVisibleWidth) right = downwellVisibleWidth;
    if (bottom > downwellDisplayHeight) bottom = downwellDisplayHeight;
    if (originX > left) left = originX;
    if (originX + 16 < right) right = originX + 16;
    if (originY > top) top = originY;
    if (originY + 12 < bottom) bottom = originY + 12;
    if (left >= right || top >= bottom) return;
    base = originX >= 0 ? originX / 16 : -((-originX + 15) / 16);
    shift = originX - base * 16;
    /* Pixels [left, right) of the pair starting at base*16 (0..31). */
    {
        const int from = left - base * 16, to = right - base * 16;
        clip = (from > 0 ? 0xffffffffUL >> from : 0xffffffffUL) &
               (to < 32 ? ~(0xffffffffUL >> to) : 0xffffffffUL);
    }
    ringHeight = renderer->target == renderer->game ? downwellGameRingHeight : downwellDisplayHeight;
    planeBytes = ringHeight * downwellBytesPerPlaneLine;
    physical = (unsigned)top;
    if (renderer->target == renderer->game) physical = (UWORD)(renderer->gameOrigin + physical) % downwellGameRingHeight;
    dest = renderer->target + physical * downwellBytesPerPlaneLine;
    endRow = bottom - originY;
    for (row = top - originY; row < endRow; ++row) {
        const UWORD above = row >= 2 ? (UWORD)((UWORD)rows[row-2] << 7) : 0;
        const UWORD shape = row >= 1 && row <= 10 ? (UWORD)((UWORD)rows[row-1] << 7) : 0;
        const UWORD below = row <= 9 ? (UWORD)((UWORD)rows[row] << 7) : 0;
        const UWORD outline = (UWORD)(shape | (UWORD)(shape << 1) | (UWORD)(shape >> 1) | above | below);
        const ULONG bits = (((ULONG)outline << 16) >> shift) & clip;
        const ULONG ink = (((ULONG)shape << 16) >> shift) & bits;
        /* The clip leaves a word's mask zero unless 0 <= its column < 24. */
        if (bits >> 16) {
            UBYTE* word = dest + base * 2;
            const UWORD m = (UWORD)(bits >> 16), i = (UWORD)(ink >> 16);
            writeWord(word, (UWORD)((readWord(word) & (UWORD)~m) | (i & low)));
            writeWord(word + planeBytes, (UWORD)((readWord(word + planeBytes) & (UWORD)~m) | (i & high)));
            if (blue) mergePlaneWord(word+2*planeBytes,m,pen&4u?i:0);
        }
        if (bits & 0xffffu) {
            UBYTE* word = dest + base * 2 + 2;
            const UWORD m = (UWORD)bits, i = (UWORD)ink;
            writeWord(word, (UWORD)((readWord(word) & (UWORD)~m) | (i & low)));
            writeWord(word + planeBytes, (UWORD)((readWord(word + planeBytes) & (UWORD)~m) | (i & high)));
            if (blue) mergePlaneWord(word+2*planeBytes,m,pen&4u?i:0);
        }
        dest += downwellBytesPerPlaneLine;
        if (++physical == ringHeight) { physical = 0; dest -= planeBytes; }
    }
}

int amigaRendererPrepareHudGlyph(AmigaHudGlyph* glyph, const UBYTE* pack,
                                  const UBYTE* end, UWORD sprite, UWORD frame) {
    const UBYTE* record = findAsset(pack, end, sprite, frame);
    unsigned row, height, width;
    ULONG offset;
    const UBYTE* data;
    if (!record || readWord(record+12) != 16) return 0;
    width = readWord(record+8); height = readWord(record+10);
    offset = readLong(record+16);
    if (!width || width > 16 || !height || height > 16 || offset > (ULONG)(end-pack) ||
        (ULONG)(end-pack)-offset < height*4) return 0;
    glyph->left = -(WORD)readWord(record+4); glyph->top = -(WORD)readWord(record+6);
    glyph->width = width; glyph->height = height;
    data = pack+offset;
    for (row=0; row<height; ++row) {
        glyph->low[row] = readWord(data+row*2);
        glyph->high[row] = readWord(data+height*2+row*2);
    }
    return 1;
}

int amigaRendererPrepareHudArt(AmigaHudArt* art, const UBYTE* pack,
                               const UBYTE* end, UWORD sprite, UWORD frame) {
    const UBYTE* record = findAsset(pack, end, sprite, frame);
    unsigned width, height, planeBytes;
    ULONG offset;
    if (!record) return 0;
    width = readWord(record+8); height = readWord(record+10);
    planeBytes = readWord(record+12) >> 3;
    offset = readLong(record+16);
    if (!width || !height || (planeBytes & 1) || planeBytes > 2*amigaHudStageWords ||
        width > planeBytes*8 || offset > (ULONG)(end-pack) ||
        (ULONG)(end-pack)-offset < (ULONG)planeBytes*height*2) return 0;
    art->data = pack + offset;
    art->left = -(WORD)readWord(record+4);
    art->top = -(WORD)readWord(record+6);
    art->width = width; art->height = height; art->planeBytes = planeBytes;
    return 1;
}

int amigaHudStageBegin(AmigaHudStage* stage, int x, int y, unsigned words, unsigned rows) {
    unsigned row, word;
    if ((x & 15) || words > amigaHudStageWords || rows > amigaHudStageRows) return 0;
    stage->x = x; stage->y = y; stage->words = words; stage->rows = rows;
    for (row = 0; row < rows; ++row)
        for (word = 0; word < words; ++word) stage->mask[row][word] = 0;
    return 1;
}

static void hudStageWrite(AmigaHudStage* stage, unsigned row, unsigned word,
                          UWORD mask, UWORD low, UWORD high) {
    stage->low[row][word] = (UWORD)((stage->low[row][word] & ~mask) | (low & mask));
    stage->high[row][word] = (UWORD)((stage->high[row][word] & ~mask) | (high & mask));
    stage->mask[row][word] |= mask;
}

int amigaHudStageFill(AmigaHudStage* stage, int x, int y, int width, int height, unsigned pen) {
    const int left = x - stage->x, top = y - stage->y;
    const UWORD low = pen & 1 ? 0xffff : 0, high = pen & 2 ? 0xffff : 0;
    int row, word;
    if (width <= 0 || height <= 0) return 1;
    if (left < 0 || top < 0 || left + width > (int)stage->words*16 ||
        top + height > (int)stage->rows) return 0;
    for (row = top; row < top + height; ++row)
        for (word = left >> 4; word <= (left + width - 1) >> 4; ++word) {
            UWORD mask = 0xffff;
            if (word == left >> 4) mask &= (UWORD)(0xffffu >> (left & 15));
            if (word == (left + width - 1) >> 4)
                mask &= (UWORD)(0xffffu << (15 - ((left + width - 1) & 15)));
            hudStageWrite(stage, (unsigned)row, (unsigned)word, mask, low, high);
        }
    return 1;
}

/* Inlined into both callers: with box 0 the clipping folds away. */
static inline __attribute__((always_inline)) int hudStagePlace(AmigaHudStage* stage, const AmigaHudArt* art,
        int anchorX, int anchorY, int pen, int box,
        unsigned firstWord, unsigned lastWord, unsigned firstRow, unsigned endRow) {
    const int left = anchorX + art->left - stage->x, top = anchorY + art->top - stage->y;
    const unsigned shift = (unsigned)left & 15, sourceWords = art->planeBytes >> 1;
    const ULONG planeBytes = (ULONG)(UWORD)art->planeBytes * (UWORD)art->height; /* prepared: <=28 and a word */
    unsigned row, word, rowEnd = art->height, wordBegin = 0, wordEnd = sourceWords;
    if (left < 0 || top < 0 || left + (int)art->width > (int)stage->words*16 ||
        top + (int)art->height > (int)stage->rows) return 0;
    row = 0;
    if (box) {
        /* Source word w reaches destination words left/16 + w and + w + 1. */
        const unsigned origin = (unsigned)left >> 4;
        row = firstRow > (unsigned)top ? firstRow - (unsigned)top : 0;
        if (endRow < (unsigned)top + rowEnd) rowEnd = endRow > (unsigned)top ? endRow - (unsigned)top : 0;
        if (lastWord < origin) return 1;
        if (firstWord > origin + 1) wordBegin = firstWord - origin - 1;
        if (lastWord - origin + 1 < wordEnd) wordEnd = lastWord - origin + 1;
    }
    for (; row < rowEnd; ++row) {
        const UBYTE* source = art->data + row * art->planeBytes;
        for (word = wordBegin; word < wordEnd; ++word) {
            const unsigned destination = ((unsigned)left >> 4) + word;
            ULONG low = readWord(source + word*2), high = readWord(source + planeBytes + word*2);
            ULONG mask;
            if (word*16 + 16 > art->width) {
                const unsigned visible = art->width > word*16 ? art->width - word*16 : 0;
                const UWORD clip = visible ? (UWORD)(0xffffu << (16 - visible)) : 0;
                low &= clip; high &= clip;
            }
            mask = low | high;
            if (!mask) continue;
            if (pen >= 0) { low = pen & 1 ? mask : 0; high = pen & 2 ? mask : 0; }
            mask <<= 16 - shift; low <<= 16 - shift; high <<= 16 - shift;
            if ((mask >> 16) && (!box || (destination >= firstWord && destination <= lastWord)))
                hudStageWrite(stage, (unsigned)top + row, destination,
                              (UWORD)(mask >> 16), (UWORD)(low >> 16), (UWORD)(high >> 16));
            if ((UWORD)mask && (!box || (destination + 1 >= firstWord && destination + 1 <= lastWord)))
                hudStageWrite(stage, (unsigned)top + row, destination + 1,
                              (UWORD)mask, (UWORD)low, (UWORD)high);
        }
    }
    return 1;
}

int amigaHudStagePlace(AmigaHudStage* stage, const AmigaHudArt* art,
                       int anchorX, int anchorY, int pen) {
    return hudStagePlace(stage, art, anchorX, anchorY, pen, 0, 0, 0, 0, 0);
}

int amigaHudStagePlaceBox(AmigaHudStage* stage, const AmigaHudArt* art, int anchorX, int anchorY, int pen,
                          unsigned firstWord, unsigned lastWord, unsigned firstRow, unsigned endRow) {
    return hudStagePlace(stage, art, anchorX, anchorY, pen, 1, firstWord, lastWord, firstRow, endRow);
}

int amigaHudStageGemmyText(AmigaHudStage* stage, const AmigaHudArt* const* glyphs, unsigned count,
                           int anchorX, int anchorY, int advance) {
    /* The string's silhouette with a one-row, one-word border, in stage
       rows and words offset by one. Every layer's pen is constant, so the
       last layer covering a pixel decides it: white over black over red. */
    UWORD silhouette[amigaHudStageRows + 2][amigaHudStageWords + 2];
    int top = 0x7fff, bottom = -1, left = 0x7fff, right = -1, row, word;
    unsigned i;
    if (!count) return 1;
    for (i = 0; i < count; ++i) {
        const AmigaHudArt* art = glyphs[i];
        const int x = anchorX + advance * (int)i + art->left - stage->x, y = anchorY + art->top - stage->y;
        if (x - 1 < 0 || y - 1 < 0 || x + 1 + (int)art->width > (int)stage->words*16 ||
            y + 1 + (int)art->height > (int)stage->rows) return 0;
        if (y < top) top = y;
        if (y + (int)art->height > bottom) bottom = y + (int)art->height;
        if (x < left) left = x;
        if (x + (int)art->width > right) right = x + (int)art->width;
    }
    /* Layers reach stage rows top-1 .. bottom and words first .. last, all
       inside the stage; each reads its neighbours, silhouette entries
       [top-1 .. bottom+2][first .. last+2]. */
    {
        const int first = (left - 1) >> 4, last = right >> 4;
        for (row = top - 1; row <= bottom + 2; ++row)
            for (word = first; word <= last + 2; ++word) silhouette[row][word] = 0;
        for (i = 0; i < count; ++i) {
            const AmigaHudArt* art = glyphs[i];
            const int x = anchorX + advance * (int)i + art->left - stage->x, y = anchorY + art->top - stage->y;
            const unsigned shift = (unsigned)x & 15, sourceWords = art->planeBytes >> 1;
            const ULONG planeBytes = (ULONG)(UWORD)art->planeBytes * (UWORD)art->height;
            unsigned r, w;
            for (r = 0; r < art->height; ++r) {
                const UBYTE* source = art->data + r * art->planeBytes;
                UWORD* target = &silhouette[y + (int)r + 1][(x >> 4) + 1];
                for (w = 0; w < sourceWords; ++w) {
                    ULONG mask = readWord(source + w*2) | readWord(source + planeBytes + w*2);
                    if (w*16 + 16 > art->width) {
                        const unsigned visible = art->width > w*16 ? art->width - w*16 : 0;
                        mask &= visible ? (UWORD)(0xffffu << (16 - visible)) : 0;
                    }
                    mask <<= 16 - shift;
                    if (mask >> 16) target[w] |= (UWORD)(mask >> 16);
                    if ((UWORD)mask) target[w + 1] |= (UWORD)mask;
                }
            }
        }
        for (row = top - 1; row <= bottom; ++row)
            for (word = first; word <= last; ++word) {
                const UWORD* line = silhouette[row + 1];
                const UWORD white = line[word + 1];
                const UWORD fromRight = (UWORD)((white << 1) | (line[word + 2] >> 15)); /* drawn at x-1 */
                const UWORD fromLeft = (UWORD)((white >> 1) | (line[word] << 15));      /* drawn at x+1 */
                const UWORD black = (UWORD)((fromLeft | silhouette[row][word + 1]) & ~white);
                const UWORD red = (UWORD)((fromRight | silhouette[row + 2][word + 1]) & ~white & ~black);
                const UWORD mask = (UWORD)(white | black | red);
                if (mask) hudStageWrite(stage, (unsigned)row, (unsigned)word, mask,
                                        (UWORD)(white | black), (UWORD)(black | red));
            }
    }
    return 1;
}

void amigaRendererPublishHudStage(AmigaRenderer* renderer, const AmigaHudStage* stage,
                                  const AmigaHudStage* overlay) {
    UBYTE* row = renderer->hud + stage->y * downwellBytesPerPlaneLine + (stage->x >> 3);
    unsigned y, word;
    for (y = 0; y < stage->rows; ++y, row += downwellBytesPerPlaneLine) {
        const int band = overlay ? stage->y + (int)y - overlay->y : -1;
        const int layered = band >= 0 && band < (int)overlay->rows;
        for (word = 0; word < stage->words; ++word) {
            UWORD mask = stage->mask[y][word], low = stage->low[y][word], high = stage->high[y][word];
            UBYTE* target = row + word*2;
            if (layered && word < overlay->words) {
                const UWORD top = overlay->mask[band][word];
                low = (UWORD)((low & ~top) | (overlay->low[band][word] & top));
                high = (UWORD)((high & ~top) | (overlay->high[band][word] & top));
                mask |= top;
            }
            if (!mask) continue;
            writeWord(target, (UWORD)((readWord(target) & ~mask) | (low & mask)));
            writeWord(target + downwellPlaneBytes,
                (UWORD)((readWord(target + downwellPlaneBytes) & ~mask) | (high & mask)));
        }
    }
}

void amigaRendererPublishHudStageShown(AmigaRenderer* renderer, const AmigaHudStage* stage,
                                       UWORD shown[amigaHudStageRows][amigaHudStageWords]) {
    UBYTE* row = renderer->hud + stage->y * downwellBytesPerPlaneLine + (stage->x >> 3);
    unsigned y, word;
    for (y = 0; y < stage->rows; ++y, row += downwellBytesPerPlaneLine)
        for (word = 0; word < stage->words; ++word) {
            const UWORD mask = stage->mask[y][word], low = stage->low[y][word], high = stage->high[y][word];
            UBYTE* target = row + word*2;
            shown[y][word] = (UWORD)(mask & (low | high));
            if (!mask) continue;
            writeWord(target, (UWORD)((readWord(target) & ~mask) | (low & mask)));
            writeWord(target + downwellPlaneBytes,
                (UWORD)((readWord(target + downwellPlaneBytes) & ~mask) | (high & mask)));
        }
}

void amigaRendererPublishHudStageBox(AmigaRenderer* renderer, const AmigaHudStage* stage,
                                     UWORD shown[amigaHudStageRows][amigaHudStageWords],
                                     unsigned firstWord, unsigned lastWord, unsigned firstRow, unsigned endRow) {
    UBYTE* row = renderer->hud + (stage->y + (int)firstRow) * downwellBytesPerPlaneLine + (stage->x >> 3);
    unsigned y, word;
    for (y = firstRow; y < endRow; ++y, row += downwellBytesPerPlaneLine)
        for (word = firstWord; word <= lastWord; ++word) {
            const UWORD mask = stage->mask[y][word], low = stage->low[y][word], high = stage->high[y][word];
            const UWORD write = (UWORD)(mask | shown[y][word]);
            UBYTE* target = row + word*2;
            shown[y][word] = (UWORD)(mask & (low | high));
            if (!write) continue;
            writeWord(target, (UWORD)((readWord(target) & ~write) | (low & mask)));
            writeWord(target + downwellPlaneBytes,
                (UWORD)((readWord(target + downwellPlaneBytes) & ~write) | (high & mask)));
        }
}

void amigaRendererEraseHudMask(AmigaRenderer* renderer, int x, int y, unsigned words, unsigned rows,
                               const UWORD mask[amigaHudStageRows][amigaHudStageWords]) {
    UBYTE* row = renderer->hud + y * downwellBytesPerPlaneLine + (x >> 3);
    unsigned r, word;
    for (r = 0; r < rows; ++r, row += downwellBytesPerPlaneLine)
        for (word = 0; word < words; ++word) {
            const UWORD clear = mask[r][word];
            UBYTE* target = row + word*2;
            if (!clear) continue;
            writeWord(target, (UWORD)(readWord(target) & ~clear));
            writeWord(target + downwellPlaneBytes, (UWORD)(readWord(target + downwellPlaneBytes) & ~clear));
        }
}

int amigaRendererPrepareWordStamp(AmigaWordStamp* stamp, const UBYTE* pack,
                                  const UBYTE* end, UWORD sprite, UWORD frame) {
    const UBYTE* record = findAsset(pack, end, sprite, frame);
    unsigned row, height, width;
    const UBYTE* data;
    if (!record || readWord(record+4) || readWord(record+6) || readWord(record+12) != 16) return 0;
    width = readWord(record+8); height = readWord(record+10);
    if (!width || width > 16 || !height || height > 8) return 0;
    if (readLong(record+16) > (ULONG)(end-pack) ||
        (ULONG)(end-pack) - readLong(record+16) < height*4) return 0;
    data = pack + readLong(record+16);
    stamp->first = 8; stamp->last = 0;
    for (row = 0; row < 8; ++row) {
        stamp->low[row] = row < height ? readWord(data + row*2) : 0;
        stamp->high[row] = row < height ? readWord(data + height*2 + row*2) : 0;
        stamp->mask[row] = (stamp->low[row] | stamp->high[row]) & (UWORD)(0xffffu << (16-width));
        if (stamp->mask[row]) {
            if (row < stamp->first) stamp->first = row;
            stamp->last = row+1;
        }
    }
    /* Retain all short row-overlap combinations. Repeated stamps drawn one
       pixel upward become one output word per scanline instead of eight
       overlapping masked draws. Highest source row is drawn last. */
    for (row = 0; row < 8; ++row) {
        unsigned last;
        UWORD low = 0, high = 0, mask = 0;
        for (last = row; last < 8; ++last) {
            const UWORD next = stamp->mask[last];
            low = (low & (UWORD)~next) | (stamp->low[last] & next);
            high = (high & (UWORD)~next) | (stamp->high[last] & next);
            mask |= next;
            stamp->runLow[row*8+last] = low;
            stamp->runHigh[row*8+last] = high;
            stamp->runMask[row*8+last] = mask;
        }
    }
    return 1;
}

int amigaRendererDrawWordStamp(AmigaRenderer* renderer, const AmigaWordStamp* stamp, int x, int y) {
    return amigaRendererDrawWordStampRun(renderer, stamp, x, y, 1);
}
int amigaRendererDrawWordStampRun(AmigaRenderer* renderer, const AmigaWordStamp* stamp, int x, int y, unsigned count) {
    int first = y + stamp->first - (int)count + 1, last = y + stamp->last, left, right, row;
    UWORD clip;
    UBYTE* target;
    if (renderer->target != renderer->hud || x < 0 || (x & 15)) return 0;
    if (!count || stamp->first >= stamp->last) return 1;
    left = renderer->clipX > x ? renderer->clipX : x;
    right = renderer->clipX + renderer->clipWidth;
    if (right > x+16) right = x+16;
    if (right > downwellVisibleWidth) right = downwellVisibleWidth;
    if (first < renderer->clipY) first = renderer->clipY;
    if (first < 0) first = 0;
    if (last > renderer->clipY + renderer->clipHeight) last = renderer->clipY + renderer->clipHeight;
    if (last > downwellDisplayHeight) last = downwellDisplayHeight;
    if (first >= last || left >= right) return 1;
    clip = (UWORD)((0xffffu >> (left-x)) & (0xffffu << (16-(right-x))));
    target = renderer->hud + first*downwellBytesPerPlaneLine + (x >> 3);
    for (row = first-y; row < last-y; ++row) {
        /* Long repeated runs have a constant fully-overlapped middle. Use
           its already-composed words once, not three table lookups and two
           source-row clamps for every scanline. Only the ends vary. */
        if (row <= 0 && row + (int)count - 1 >= 7) {
            const int end = last-y < 1 ? last-y : 1;
            const UWORD mask = stamp->runMask[7] & clip;
            if (mask) amigaRendererFillHudWordColumn(renderer->hud, x >> 4,
                row+y, end+y, mask, stamp->runLow[7], stamp->runHigh[7]);
            target += (end-row)*downwellBytesPerPlaneLine;
            row = end-1;
            continue;
        }
        const unsigned startRow = row < 0 ? 0 : row;
        const unsigned endRow = row + (int)count - 1 > 7 ? 7 : row + count - 1;
        const unsigned index = startRow*8 + endRow;
        const UWORD mask = stamp->runMask[index] & clip;
        if (mask) {
            writeWord(target, (readWord(target) & (UWORD)~mask) | (stamp->runLow[index] & mask));
            writeWord(target + downwellPlaneBytes,
                (readWord(target + downwellPlaneBytes) & (UWORD)~mask) | (stamp->runHigh[index] & mask));
        }
        target += downwellBytesPerPlaneLine;
    }
    return 1;
}

int amigaRendererAssetBounds(const UBYTE* pack, const UBYTE* packEnd,
                             UWORD sprite, UWORD frame, int anchorX,
                             int anchorY, int flipX, int* x, int* y,
                             int* width, int* height) {
    const UBYTE* record = findAsset(pack, packEnd, sprite, frame);
    if (!record) return 0;
    *width = readWord(record + 8);
    *height = readWord(record + 10);
    *x = flipX ? anchorX + (WORD)readWord(record + 4) - *width
               : anchorX - (WORD)readWord(record + 4);
    *y = anchorY - (WORD)readWord(record + 6);
    return 1;
}

const UBYTE* amigaRendererAssetPixels(const UBYTE* pack, const UBYTE* packEnd,
                                      UWORD sprite, UWORD frame, int* originX,
                                      int* originY, int* width, int* height,
                                      int* planeBytes) {
    const UBYTE* record = findAsset(pack, packEnd, sprite, frame);
    const UBYTE* data;
    if (!record) return 0;
    data = pack + readLong(record + 16);
    if (data < pack || data + readLong(record + 20) > packEnd) return 0;
    *originX = (WORD)readWord(record + 4);
    *originY = (WORD)readWord(record + 6);
    *width = readWord(record + 8);
    *height = readWord(record + 10);
    *planeBytes = readWord(record + 12) >> 3;
    return data;
}

void amigaRendererDrawAssetRows(AmigaRenderer* renderer, const UBYTE* data,
                                int originX, int originY, int width, int height,
                                int anchorX, int anchorY, int firstRow, int lastRow) {
    /* Rows outside [firstRow, lastRow) are empty: clip them away, and
       drawAssetNormal composes exactly what the whole frame would. */
    AmigaRenderer rows = *renderer;
    const int top = anchorY - originY + firstRow, bottom = anchorY - originY + lastRow;
    int clipBottom = rows.clipY + rows.clipHeight;
    if (rows.clipY < top) rows.clipY = top;
    if (clipBottom > bottom) clipBottom = bottom;
    if (rows.clipY >= clipBottom) return;
    rows.clipHeight = clipBottom - rows.clipY;
    drawAssetNormal(&rows, data, originX, originY, width, height,
                    (width + 15) / 16 * 2, anchorX, anchorY, -1);
}

void amigaRendererDrawWordRows(AmigaRenderer* renderer, const UWORD* rows,
                               int left, int top, int count) {
    int clipLeft = renderer->clipX, clipTop = renderer->clipY;
    int clipRight = renderer->clipX + renderer->clipWidth;
    int clipBottom = renderer->clipY + renderer->clipHeight;
    const int game = renderer->target == renderer->game;
    const int blue = drawsBluePlane(renderer);
    const ULONG planeBytes = game ? downwellGameRingPlaneBytes : downwellPlaneBytes;
    const unsigned targetHeight = game ? downwellGameRingHeight : downwellDisplayHeight;
    int y, shift, baseWord, from, to;
    unsigned targetY;
    ULONG clip;
    UBYTE* targetRow;
    if (clipLeft < 0) clipLeft = 0;
    if (clipTop < 0) clipTop = 0;
    if (clipRight > downwellVisibleWidth) clipRight = downwellVisibleWidth;
    if (clipBottom > downwellDisplayHeight) clipBottom = downwellDisplayHeight;
    if (clipLeft < left) clipLeft = left;
    if (clipRight > left + 16) clipRight = left + 16;
    if (clipTop < top) clipTop = top;
    if (clipBottom > top + count) clipBottom = top + count;
    if (clipLeft >= clipRight || clipTop >= clipBottom) return;
    shift = left & 15;
    baseWord = (left - shift) / 16;
    from = clipLeft - baseWord * 16; to = clipRight - baseWord * 16;
    clip = (from > 0 ? 0xffffffffUL >> from : 0xffffffffUL) &
           (to < 32 ? ~(0xffffffffUL >> to) : 0xffffffffUL);
    targetY = (unsigned)clipTop;
    if (game) targetY = (UWORD)(renderer->gameOrigin + targetY) % downwellGameRingHeight;
    targetRow = renderer->target + targetY * downwellBytesPerPlaneLine + baseWord * 2;
    rows += 2 * (clipTop - top);
    for (y = clipTop; y < clipBottom; ++y, rows += 2) {
        const UWORD a = rows[0], b = rows[1];
        const ULONG mask = ((((ULONG)(UWORD)(a | b)) << 16) >> shift) & clip;
        if (mask) {
            const ULONG low = (((ULONG)a << 16) >> shift) & mask;
            const ULONG high = (((ULONG)b << 16) >> shift) & mask;
            if (mask >> 16) {
                const UWORD m = (UWORD)(mask >> 16);
                writeWord(targetRow, (UWORD)((readWord(targetRow) & (UWORD)~m) | (UWORD)(low >> 16)));
                writeWord(targetRow + planeBytes,
                    (UWORD)((readWord(targetRow + planeBytes) & (UWORD)~m) | (UWORD)(high >> 16)));
                if (blue) mergePlaneWord(targetRow+2*planeBytes,m,0);
            }
            if (mask & 0xffffu) {
                const UWORD m = (UWORD)mask;
                writeWord(targetRow + 2, (UWORD)((readWord(targetRow + 2) & (UWORD)~m) | (UWORD)low));
                writeWord(targetRow + 2 + planeBytes,
                    (UWORD)((readWord(targetRow + 2 + planeBytes) & (UWORD)~m) | (UWORD)high));
                if (blue) mergePlaneWord(targetRow+2+2*planeBytes,m,0);
            }
        }
        targetRow += downwellBytesPerPlaneLine;
        if (++targetY == targetHeight) {
            targetY = 0;
            targetRow = renderer->target + baseWord * 2;
        }
    }
}

int amigaRendererBlueMaskRows(const UBYTE* pack, const UBYTE* packEnd, UWORD sprite, UWORD frame,
                              UWORD* masks, int capacity, int* left, int* top, int* count) {
    int originX, originY, width, height, planeBytes, row, i;
    unsigned first = 255, last = 0, used = 0, word = 0;
    ULONG plane;
    const UBYTE* data = amigaRendererAssetPixels(pack, packEnd, sprite,
        (UWORD)(frame + downwellBlueFrameOffset), &originX, &originY, &width, &height, &planeBytes);
    *left = *top = *count = 0;
    if (!data) return 1; /* no blue pixel in this frame */
    if (planeBytes <= 0 || (planeBytes & 1) || height <= 0) return 0;
    plane = (ULONG)(UWORD)planeBytes * (UWORD)height;
    for (row = 0; row < height; ++row)
        for (i = 0; i < planeBytes; ++i)
            if (data[row * planeBytes + i] | data[plane + row * planeBytes + i]) {
                if (first == 255) first = (unsigned)row;
                last = (unsigned)row + 1; used |= 1u << (i / 2);
            }
    if (first == 255) return 1;
    if ((used & (used - 1)) || (int)(last - first) > capacity) return 0;
    while (!(used & (1u << word))) ++word;
    for (row = (int)first; row < (int)last; ++row) {
        const UBYTE* p = data + row * planeBytes + word * 2;
        masks[row - (int)first] = (UWORD)((p[0] | p[plane]) << 8 | (p[1] | p[plane + 1]));
    }
    *left = 16 * (int)word - originX;
    *top = (int)first - originY;
    *count = (int)(last - first);
    return 1;
}

void amigaRendererDrawMaskWordRows(AmigaRenderer* renderer, const UWORD* masks,
                                   int left, int top, int count, unsigned pen) {
    int clipLeft = renderer->clipX, clipTop = renderer->clipY;
    int clipRight = renderer->clipX + renderer->clipWidth;
    int clipBottom = renderer->clipY + renderer->clipHeight;
    const int game = renderer->target == renderer->game;
    const int blue = drawsBluePlane(renderer);
    const ULONG planeBytes = game ? downwellGameRingPlaneBytes : downwellPlaneBytes;
    const unsigned targetHeight = game ? downwellGameRingHeight : downwellDisplayHeight;
    const ULONG paint0 = pen & 1 ? 0xffffffffUL : 0, paint1 = pen & 2 ? 0xffffffffUL : 0,
        paint2 = pen & 4 ? 0xffffffffUL : 0;
    int y, shift, baseWord, from, to;
    unsigned targetY;
    ULONG clip;
    UBYTE* targetRow;
    if (clipLeft < 0) clipLeft = 0;
    if (clipTop < 0) clipTop = 0;
    if (clipRight > downwellVisibleWidth) clipRight = downwellVisibleWidth;
    if (clipBottom > downwellDisplayHeight) clipBottom = downwellDisplayHeight;
    if (clipLeft < left) clipLeft = left;
    if (clipRight > left + 16) clipRight = left + 16;
    if (clipTop < top) clipTop = top;
    if (clipBottom > top + count) clipBottom = top + count;
    if (clipLeft >= clipRight || clipTop >= clipBottom) return;
    shift = left & 15;
    baseWord = (left - shift) / 16;
    from = clipLeft - baseWord * 16; to = clipRight - baseWord * 16;
    clip = (from > 0 ? 0xffffffffUL >> from : 0xffffffffUL) &
           (to < 32 ? ~(0xffffffffUL >> to) : 0xffffffffUL);
    targetY = (unsigned)clipTop;
    if (game) targetY = (UWORD)(renderer->gameOrigin + targetY) % downwellGameRingHeight;
    targetRow = renderer->target + targetY * downwellBytesPerPlaneLine + baseWord * 2;
    masks += clipTop - top;
    for (y = clipTop; y < clipBottom; ++y, ++masks) {
        const ULONG mask = (((ULONG)*masks << 16) >> shift) & clip;
        if (mask >> 16) {
            const UWORD m = (UWORD)(mask >> 16);
            mergePlaneWord(targetRow, m, (UWORD)(paint0 >> 16));
            mergePlaneWord(targetRow + planeBytes, m, (UWORD)(paint1 >> 16));
            if (blue) mergePlaneWord(targetRow + 2 * planeBytes, m, (UWORD)(paint2 >> 16));
        }
        if (mask & 0xffffu) {
            const UWORD m = (UWORD)mask;
            mergePlaneWord(targetRow + 2, m, (UWORD)paint0);
            mergePlaneWord(targetRow + 2 + planeBytes, m, (UWORD)paint1);
            if (blue) mergePlaneWord(targetRow + 2 + 2 * planeBytes, m, (UWORD)paint2);
        }
        targetRow += downwellBytesPerPlaneLine;
        if (++targetY == targetHeight) {
            targetY = 0;
            targetRow = renderer->target + baseWord * 2;
        }
    }
}

/* A3.2: a mirrored copy of a two-plane frame (planes 0 and 1, then their
   union as the mask) for the word compositor, instead of composing a flipped
   frame pixel by pixel. Returns 0 when it does not fit the buffer. */
static const UBYTE* mirroredFrame(const UBYTE* data, int width, int height, int planeBytes) {
    static UBYTE reversed[256];
    static int reversedReady;
    static UBYTE mirrored[3 * 8 * 96];
    UBYTE row[8];
    const ULONG plane = (ULONG)(UWORD)planeBytes * (UWORD)height;
    const int pad = planeBytes * 8 - width, q = pad >> 3, r = pad & 7;
    int y, p, i;
    if (planeBytes <= 0 || planeBytes > 8 || height <= 0 || 3 * plane > sizeof mirrored ||
        width <= 0 || pad < 0)
        return 0;
    if (!reversedReady) {
        for (i = 0; i < 256; ++i) {
            unsigned v = 0, b;
            for (b = 0; b < 8; ++b) if (i & (1 << b)) v |= 0x80u >> b;
            reversed[i] = (UBYTE)v;
        }
        reversedReady = 1;
    }
    for (p = 0; p < 2; ++p)
        for (y = 0; y < height; ++y) {
            const UBYTE* source = data + p * plane + (ULONG)(UWORD)y * (UWORD)planeBytes;
            UBYTE* target = mirrored + p * plane + (ULONG)(UWORD)y * (UWORD)planeBytes;
            for (i = 0; i < planeBytes; ++i) row[i] = reversed[source[planeBytes - 1 - i]];
            for (i = 0; i < planeBytes; ++i) {
                const unsigned hi = i + q < planeBytes ? row[i + q] : 0;
                const unsigned lo = i + q + 1 < planeBytes ? row[i + q + 1] : 0;
                target[i] = (UBYTE)(r ? (hi << r) | (lo >> (8 - r)) : hi);
            }
        }
    for (i = 0; i < (int)plane; ++i) mirrored[2 * plane + i] = mirrored[i] | mirrored[plane + i];
    return mirrored;
}

/* A3.5: an unflipped one-word blue frame (the Aquifer's wall tile 72 and
   most accent sprites) paints its pen-6 coverage as cached word rows,
   equal to amigaRendererDrawAssetPen(..., 6) (renderer test). Entries are
   keyed by pack, sprite and frame; a frame too wide or tall is remembered
   and takes the general pen draw. */
typedef struct BlueOverlayEntry {
    const UBYTE* pack; UWORD sprite, frame;
    signed char state; /* 0 empty, 1 word rows, 2 general */
    signed char left, top, count;
    UWORD masks[24];
} BlueOverlayEntry;
static BlueOverlayEntry blueOverlays[32];
#ifndef DOWNWELL_PLATFORM_AMIGA
int amigaRendererBlueOverlayCache = 1; /* host tests: 0 forces the general pen draw */
#endif
static void drawBlueOverlay(AmigaRenderer* renderer, const UBYTE* pack, const UBYTE* packEnd,
                            UWORD sprite, UWORD frame, int anchorX, int anchorY, int flipX) {
    BlueOverlayEntry* entry = &blueOverlays[(unsigned)(sprite * 7u + frame) & 31u];
#ifndef DOWNWELL_PLATFORM_AMIGA
    if (!amigaRendererBlueOverlayCache) entry = 0;
#endif
    if (!flipX && entry) {
        if (entry->state == 0 || entry->pack != pack || entry->sprite != sprite || entry->frame != frame) {
            int left = 0, top = 0, count = 0;
            entry->pack = pack; entry->sprite = sprite; entry->frame = frame;
            entry->state = 2;
            if (amigaRendererBlueMaskRows(pack, packEnd, sprite, frame, entry->masks, 24,
                                          &left, &top, &count) &&
                left >= -128 && left < 128 && top >= -128 && top < 128) {
                entry->state = 1;
                entry->left = (signed char)left; entry->top = (signed char)top;
                entry->count = (signed char)count;
            }
        }
        if (entry->state == 1) {
            if (entry->count)
                amigaRendererDrawMaskWordRows(renderer, entry->masks, anchorX + entry->left,
                                              anchorY + entry->top, entry->count, 6);
            return;
        }
    }
    amigaRendererDrawAssetPen(renderer,pack,packEnd,sprite,frame+downwellBlueFrameOffset,
                              anchorX,anchorY,flipX,6);
}

void amigaRendererDrawAsset(AmigaRenderer* renderer,
                            const UBYTE* pack, const UBYTE* packEnd,
                            UWORD sprite, UWORD frame,
                            int anchorX, int anchorY, int flipX) {
    const UBYTE* record = flipX ? findAsset(pack, packEnd, 62000 + sprite, frame) : 0;
    if (record) flipX = 0;
    else record = findAsset(pack, packEnd, sprite, frame);
    const UBYTE* data;
    const UBYTE* mirrored;
    int originX;
    int originY;
    int width;
    int height;
    int dataWidth;
    int planeBytes;
    int y;
    int x;
    if (!record)
        return;
    originX = (WORD)readWord(record + 4);
    originY = (WORD)readWord(record + 6);
    width = readWord(record + 8);
    height = readWord(record + 10);
    dataWidth = readWord(record + 12);
    planeBytes = dataWidth >> 3;
    data = pack + readLong(record + 16);
    if (data < pack || data + readLong(record + 20) > packEnd)
        return;

    if (!flipX) {
        drawAssetNormal(renderer, data, originX, originY,
                        width, height, planeBytes, anchorX, anchorY, -1);
    } else if ((mirrored = mirroredFrame(data, width, height, planeBytes)) != 0) {
        /* The buffer is reused: never let the blitter cache it as art. */
        AmigaRenderer cpu = *renderer;
        cpu.blitterEnabled = 0;
        drawAssetNormal(&cpu, mirrored, width - originX, originY,
                        width, height, planeBytes, anchorX, anchorY, -1);
    } else for (y = 0; y < height; ++y) {
        const ULONG sourcePlaneBytes = (ULONG)planeBytes * (ULONG)height;
        const UBYTE* row = data + y * planeBytes;
        for (x = 0; x < width; ++x) {
            const UBYTE mask = (UBYTE)(0x80u >> (x & 7));
            unsigned pen = (row[x >> 3] & mask) ? 1u : 0u;
            pen |= (row[sourcePlaneBytes + (x >> 3)] & mask) ? 2u : 0u;
            if (pen) {
                const int drawX = flipX ? anchorX + originX - 1 - x
                                        : anchorX - originX + x;
                setPixel(renderer, drawX, anchorY - originY + y, pen);
            }
        }
    }
    if (drawsBluePlane(renderer) && amigaAssetHasBlueAccent(sprite))
        drawBlueOverlay(renderer,pack,packEnd,sprite,frame,anchorX,anchorY,flipX);
}

int amigaRendererDrawAssetOutlined(AmigaRenderer* renderer,
                                   const UBYTE* pack, const UBYTE* packEnd,
                                   UWORD sprite, UWORD frame,
                                   int anchorX, int anchorY, unsigned fillPen) {
    const UBYTE* record = findAsset(pack, packEnd, sprite, frame);
    const UBYTE* data;
    int width, height, planeBytes, left, top;
    int clipLeft, clipTop, clipRight, clipBottom, firstWord, lastWord, y;
    ULONG sourcePlaneBytes;
    UWORD firstMask, lastMask;
    const UWORD fillLow = fillPen & 1 ? 0xffffu : 0, fillHigh = fillPen & 2 ? 0xffffu : 0;
    if (!record || renderer->target == renderer->game)
        return 0;
    width = readWord(record + 8);
    height = readWord(record + 10);
    planeBytes = readWord(record + 12) >> 3;
    if (!width || !height || (planeBytes & 1))
        return 0;
    data = pack + readLong(record + 16);
    if (data < pack || data + readLong(record + 20) > packEnd)
        return 0;
    left = anchorX - (WORD)readWord(record + 4);
    top = anchorY - (WORD)readWord(record + 6);
    sourcePlaneBytes = (ULONG)(UWORD)planeBytes * (UWORD)height;
    /* The outline reaches one pixel past the asset on every side. */
    clipLeft = renderer->clipX;
    clipTop = renderer->clipY;
    clipRight = renderer->clipX + renderer->clipWidth;
    clipBottom = renderer->clipY + renderer->clipHeight;
    if (clipLeft < 0) clipLeft = 0;
    if (clipTop < 0) clipTop = 0;
    if (clipRight > downwellVisibleWidth) clipRight = downwellVisibleWidth;
    if (clipBottom > downwellDisplayHeight) clipBottom = downwellDisplayHeight;
    if (clipLeft < left - 1) clipLeft = left - 1;
    if (clipTop < top - 1) clipTop = top - 1;
    if (clipRight > left + width + 1) clipRight = left + width + 1;
    if (clipBottom > top + height + 1) clipBottom = top + height + 1;
    if (clipLeft >= clipRight || clipTop >= clipBottom)
        return 1;
    firstWord = clipLeft >> 4;
    lastWord = (clipRight - 1) >> 4;
    firstMask = (UWORD)(0xffffu >> (clipLeft & 15));
    lastMask = (UWORD)(0xffffu << (15 - ((clipRight - 1) & 15)));
    for (y = clipTop; y < clipBottom; ++y) {
        const int row = y - top;
        /* Source rows row-1, row and row+1; a missing row is empty. */
        const UBYTE* above = row - 1 >= 0 && row - 1 < height ? data + (ULONG)(UWORD)(row - 1) * (UWORD)planeBytes : 0;
        const UBYTE* centre = row >= 0 && row < height ? data + (ULONG)(UWORD)row * (UWORD)planeBytes : 0;
        const UBYTE* below = row + 1 < height && row + 1 >= 0 ? data + (ULONG)(UWORD)(row + 1) * (UWORD)planeBytes : 0;
        UBYTE* targetRow = renderer->target + (ULONG)(UWORD)y * downwellBytesPerPlaneLine;
        int word;
        for (word = firstWord; word <= lastWord; ++word) {
            const int x = word * 16 - left;
            UWORD c = 0, around = 0, mask;
            UBYTE* target = targetRow + word * 2;
            if (centre) {
                c = (UWORD)(sourceSpanWord(centre, planeBytes, x) |
                            sourceSpanWord(centre + sourcePlaneBytes, planeBytes, x));
                /* Drawn at x+1 a source pixel lands one to the right; at x-1
                   one to the left. */
                around = (UWORD)(sourceSpanWord(centre, planeBytes, x - 1) |
                                 sourceSpanWord(centre + sourcePlaneBytes, planeBytes, x - 1) |
                                 sourceSpanWord(centre, planeBytes, x + 1) |
                                 sourceSpanWord(centre + sourcePlaneBytes, planeBytes, x + 1));
            }
            if (above)
                around |= (UWORD)(sourceSpanWord(above, planeBytes, x) |
                                  sourceSpanWord(above + sourcePlaneBytes, planeBytes, x));
            if (below)
                around |= (UWORD)(sourceSpanWord(below, planeBytes, x) |
                                  sourceSpanWord(below + sourcePlaneBytes, planeBytes, x));
            mask = (UWORD)(c | around);
            if (word == firstWord) mask &= firstMask;
            if (word == lastWord) mask &= lastMask;
            if (!mask) continue;
            {
                /* The outline is pen 3 in both planes; the fill wins. */
                const UWORD low = (UWORD)(((UWORD)~c) | (c & fillLow));
                const UWORD high = (UWORD)(((UWORD)~c) | (c & fillHigh));
                writeWord(target, (UWORD)((readWord(target) & (UWORD)~mask) | (low & mask)));
                writeWord(target + downwellPlaneBytes,
                    (UWORD)((readWord(target + downwellPlaneBytes) & (UWORD)~mask) | (high & mask)));
            }
        }
    }
    return 1;
}

void amigaRendererDrawAssetPen(AmigaRenderer* renderer,
                               const UBYTE* pack, const UBYTE* packEnd,
                               UWORD sprite, UWORD frame,
                               int anchorX, int anchorY, int flipX,
                               unsigned outputPen) {
    const UBYTE* record = findAsset(pack, packEnd, sprite, frame);
    const UBYTE* data;
    int originX;
    int originY;
    int width;
    int height;
    int dataWidth;
    int planeBytes;
    int y;
    int x;
    if (!record)
        return;
    originX = (WORD)readWord(record + 4);
    originY = (WORD)readWord(record + 6);
    width = readWord(record + 8);
    height = readWord(record + 10);
    dataWidth = readWord(record + 12);
    planeBytes = dataWidth >> 3;
    data = pack + readLong(record + 16);
    if (data < pack || data + readLong(record + 20) > packEnd)
        return;
    if (!flipX) {
        drawAssetNormal(renderer, data, originX, originY,
                        width, height, planeBytes, anchorX, anchorY, (int)(outputPen & 7));
        return;
    }
    {
        const UBYTE* mirrored = mirroredFrame(data, width, height, planeBytes);
        if (mirrored) {
            AmigaRenderer cpu = *renderer;
            cpu.blitterEnabled = 0;
            drawAssetNormal(&cpu, mirrored, width - originX, originY,
                            width, height, planeBytes, anchorX, anchorY, (int)(outputPen & 7));
            return;
        }
    }
    for (y = 0; y < height; ++y) {
        const ULONG sourcePlaneBytes = (ULONG)planeBytes * (ULONG)height;
        const UBYTE* row = data + y * planeBytes;
        for (x = 0; x < width; ++x) {
            const UBYTE mask = (UBYTE)(0x80u >> (x & 7));
            if ((row[x >> 3] | row[sourcePlaneBytes + (x >> 3)]) & mask) {
                const int drawX = flipX ? anchorX + originX - 1 - x
                                        : anchorX - originX + x;
                setPixel(renderer, drawX, anchorY - originY + y, outputPen);
            }
        }
    }
}

static int hardwareSpriteOpaqueBounds(const UBYTE* record,
                                      const UBYTE* pack,
                                      const UBYTE* packEnd,
                                      int* left, int* right) {
    const int width = readWord(record + 8);
    const int height = readWord(record + 10);
    const int planeBytes = readWord(record + 12) >> 3;
    const ULONG planeSize = (ULONG)planeBytes * (ULONG)height;
    const UBYTE* data = pack + readLong(record + 16);
    int minimum = width;
    int maximum = -1;
    int y;
    int x;
    if (data < pack || data + readLong(record + 20) > packEnd ||
        readLong(record + 20) < planeSize * 2)
        return 0;
    for (y = 0; y < height; ++y) {
        const UBYTE* plane0 = data + y * planeBytes;
        const UBYTE* plane1 = plane0 + planeSize;
        for (x = 0; x < width; ++x) {
            const UBYTE mask = (UBYTE)(0x80u >> (x & 7));
            if (((plane0[x >> 3] | plane1[x >> 3]) & mask) == 0)
                continue;
            if (x < minimum) minimum = x;
            if (x > maximum) maximum = x;
        }
    }
    if (maximum < minimum) {
        minimum = 0;
        maximum = 0;
    }
    *left = minimum;
    *right = maximum;
    return 1;
}

unsigned amigaRendererHardwareSpritePartCount(
    const UBYTE* pack, const UBYTE* packEnd, UWORD sprite, UWORD frame) {
    const UBYTE* prepared = findAsset(pack, packEnd, 63000 + sprite, frame * 8);
    if (prepared) return readWord(prepared + 14) >> 8;
#ifdef DOWNWELL_PLATFORM_AMIGA
    return 0; // A missing offline asset is an error, never runtime conversion.
#endif
    const UBYTE* record = findAsset(pack, packEnd, sprite, frame);
    int left;
    int right;
    if (!record || !hardwareSpriteOpaqueBounds(
            record, pack, packEnd, &left, &right))
        return 0;
    return (unsigned)(right - left + 16) / 16u;
}

/* Gameplay part streams stay in ordinary RAM; garden DMA records (flag 4,
   no part count) remain resident. Compact only their unused directory entries,
   never the bytes/relative layout of the retained planar and garden payload. */
static int chipPackLayout(const UBYTE* pack,const UBYTE* end,ULONG* count,
                         ULONG* retained,ULONG* payload,ULONG* cutoff) {
    ULONG i,size,previous=0;
    if(!pack||!end||end-pack<20)return 0;
    size=(ULONG)(end-pack);
    if(readLong(pack)!=0x44574150UL||readWord(pack+4)!=2||readWord(pack+6)!=20)return 0;
    *count=readLong(pack+8);
    if(*count>(size-20)/24)return 0;
    *payload=20+*count*24;*cutoff=size;*retained=0;
    for(i=0;i<*count;++i){
        const UBYTE* r=pack+20+i*24;
        const ULONG key=readLong(r),offset=readLong(r+16),length=readLong(r+20);
        const UWORD flags=readWord(r+14);
        if((i&&key<=previous)||offset<*payload||(offset&1)||offset>size||length>size-offset)return 0;
        previous=key;
        if((flags&4)&&(flags>>8)){if(offset<*cutoff)*cutoff=offset;}
        else ++*retained;
    }
    for(i=0;i<*count;++i){
        const UBYTE* r=pack+20+i*24;const UWORD flags=readWord(r+14);
        if(!((flags&4)&&(flags>>8))&&
           (readLong(r+16)>*cutoff||readLong(r+20)>*cutoff-readLong(r+16)))return 0;
    }
    return 1;
}
ULONG amigaRendererChipPackBytes(const UBYTE* pack, const UBYTE* end) {
    ULONG count,retained,payload,cutoff;
    return chipPackLayout(pack,end,&count,&retained,&payload,&cutoff)
        ?20+retained*24+cutoff-payload:0;
}
int amigaRendererCopyChipPack(const UBYTE* pack,const UBYTE* end,UBYTE* destination,ULONG bytes){
    ULONG count,retained,payload,cutoff,i,j,out=20,shift,size;
    if(!destination||!chipPackLayout(pack,end,&count,&retained,&payload,&cutoff))return 0;
    shift=(count-retained)*24;size=cutoff-shift;
    if(bytes<size)return 0;
    for(i=0;i<20;++i)destination[i]=pack[i];
    writeWord(destination+8,(UWORD)(retained>>16));writeWord(destination+10,(UWORD)retained);
    for(i=0;i<count;++i){
        const UBYTE* r=pack+20+i*24;const UWORD flags=readWord(r+14);
        ULONG offset;
        if((flags&4)&&(flags>>8))continue;
        for(j=0;j<24;++j)destination[out+j]=r[j];
        offset=readLong(r+16)-shift;
        writeWord(destination+out+16,(UWORD)(offset>>16));writeWord(destination+out+18,(UWORD)offset);
        out+=24;
    }
    for(i=payload;i<cutoff;++i)destination[i-shift]=pack[i];
    return 1;
}

#if defined(DOWNWELL_PLATFORM_AMIGA) || defined(DOWNWELL_TEST_SPRITE_CACHE)
static struct {
    UWORD* destination;
    const UBYTE* source;
    int height;
} hardwareSpriteCopies[16];
#endif

void amigaRendererReleaseHardwareSpriteCopies(void) {
    /* The source address is a valid content key only within one immutable
       bank lifetime. Call before releasing either source or destination RAM. */
#if defined(DOWNWELL_PLATFORM_AMIGA) || defined(DOWNWELL_TEST_SPRITE_CACHE)
    memset(hardwareSpriteCopies, 0, sizeof hardwareSpriteCopies);
#endif
}

static int buildHardwareSpritePart(
    const UBYTE* prepared,
    const UBYTE* pack, const UBYTE* packEnd,
    UWORD sprite, UWORD frame, unsigned part,
    int anchorX, int anchorY, int flipX,
    UWORD* destination, unsigned destinationHeight) {
    const UBYTE* record;
    const UBYTE* data;
    UBYTE* control = (UBYTE*)destination;
    int originX;
    int originY;
    int width;
    int height;
    int dataWidth;
    int planeBytes;
    int cropX;
    int opaqueLeft;
    int opaqueRight;
    int displayedLeft;
    int displayedRight;
    unsigned partCount;
    int logicalStartX;
    int visibleLeft;
    int visibleRight;
    int startX;
    int startY;
    int stopY;
    int logicalTop;
    int sourceTop;
    int visibleHeight;
    int y;
    int x;
    if (prepared) {
        height = readWord(prepared + 10);
        if (height > (int)destinationHeight) return 0;
        logicalStartX = anchorX - (WORD)readWord(prepared + 4);
        logicalTop = anchorY - (WORD)readWord(prepared + 6);
        sourceTop = logicalTop < 0 ? -logicalTop : 0;
        visibleHeight = height - sourceTop;
        if (logicalTop < 0) logicalTop = 0;
        if (logicalTop + visibleHeight > downwellDisplayHeight)
            visibleHeight = downwellDisplayHeight - logicalTop;
        if (logicalStartX + 16 <= downwellPlayfieldX ||
            logicalStartX >= downwellPlayfieldX + downwellPlayfieldWidth ||
            visibleHeight <= 0) {
            destination[0] = destination[1] = 0;
            return 2;
        }
        data = pack + readLong(prepared + 16);
        if (data + height * 4 > packEnd || readLong(prepared + 20) < (ULONG)height * 4)
            return 0;
        startX = downwellDisplayHStart + logicalStartX;
        startY = downwellDisplayVStart + logicalTop;
        stopY = startY + visibleHeight;
        control[0] = (UBYTE)startY;
        control[1] = (UBYTE)(startX >> 1);
        control[2] = (UBYTE)stopY;
        control[3] = (UBYTE)((startX & 1) | (stopY > 255 ? 2 : 0) | (startY > 255 ? 4 : 0));
        /* Immutable host-converted words. PF2 priority masks horizontal edges. */
#if defined(DOWNWELL_PLATFORM_AMIGA) || defined(DOWNWELL_TEST_SPRITE_CACHE)
        {
            unsigned slot;
            const UBYTE* source = data + sourceTop * 4;
            for (slot = 0; slot < 16; ++slot)
                if (!hardwareSpriteCopies[slot].destination || hardwareSpriteCopies[slot].destination == destination)
                    break;
            if (slot < 16) {
                if (hardwareSpriteCopies[slot].destination == destination &&
                    hardwareSpriteCopies[slot].source == source && hardwareSpriteCopies[slot].height == visibleHeight) {
                    DW_PROFILE_COUNT(counterSpriteHeaderOnly);
                    return 1; // Only the four-byte position header changed.
                }
                hardwareSpriteCopies[slot].destination = destination;
                hardwareSpriteCopies[slot].source = source;
                hardwareSpriteCopies[slot].height = visibleHeight;
            }
        }
#endif
        DW_PROFILE_COUNT(counterSpritePayloadCopies);
        DW_PROFILE_ADD(counterSpritePayloadWords, visibleHeight * 2);
        for (y = 0; y < visibleHeight * 2; ++y)
            destination[2 + y] = readWord(data + sourceTop * 4 + y * 2);
        destination[2 + visibleHeight * 2] = destination[3 + visibleHeight * 2] = 0;
        return 1;
    }
#ifdef DOWNWELL_PLATFORM_AMIGA
    return 0;
#endif
    record = findAsset(pack, packEnd, sprite, frame);
    if (!record)
        return 0;
    originX = (WORD)readWord(record + 4);
    originY = (WORD)readWord(record + 6);
    width = readWord(record + 8);
    height = readWord(record + 10);
    dataWidth = readWord(record + 12);
    planeBytes = dataWidth >> 3;
    data = pack + readLong(record + 16);
    if (height > (int)destinationHeight || width < 16 ||
        data < pack || data + readLong(record + 20) > packEnd)
        return 0;

    if (!hardwareSpriteOpaqueBounds(record, pack, packEnd,
                                    &opaqueLeft, &opaqueRight))
        return 0;
    displayedLeft = flipX ? width - 1 - opaqueRight : opaqueLeft;
    displayedRight = flipX ? width - 1 - opaqueLeft : opaqueRight;
    partCount = (unsigned)(displayedRight - displayedLeft + 16) / 16u;
    if (part >= partCount)
        return 0;
    if (partCount == 1) {
        cropX = displayedLeft -
                (16 - (displayedRight - displayedLeft + 1)) / 2;
        if (cropX < 0) cropX = 0;
        if (cropX > width - 16) cropX = width - 16;
    } else {
        cropX = displayedLeft + (int)part * 16;
    }
    logicalStartX = flipX ? anchorX + originX - width + cropX
                          : anchorX - originX + cropX;
    visibleLeft = logicalStartX;
    visibleRight = logicalStartX + 16;
    if (visibleLeft < downwellPlayfieldX)
        visibleLeft = downwellPlayfieldX;
    if (visibleRight > downwellPlayfieldX + downwellPlayfieldWidth)
        visibleRight = downwellPlayfieldX + downwellPlayfieldWidth;
    if (visibleLeft >= visibleRight) {
        destination[0] = 0;
        destination[1] = 0;
        destination[2] = 0;
        destination[3] = 0;
        return 2;
    }
    logicalTop = anchorY - originY;
    sourceTop = 0;
    visibleHeight = height;
    if (logicalTop < 0) {
        sourceTop = -logicalTop;
        visibleHeight -= sourceTop;
        logicalTop = 0;
    }
    if (logicalTop + visibleHeight > downwellDisplayHeight)
        visibleHeight = downwellDisplayHeight - logicalTop;
    if (visibleHeight <= 0) {
        destination[0] = 0;
        destination[1] = 0;
        destination[2] = 0;
        destination[3] = 0;
        return 2;
    }
    startX = downwellDisplayHStart + logicalStartX;
    startY = downwellDisplayVStart + logicalTop;
    stopY = startY + visibleHeight;
    control[0] = (UBYTE)startY;
    control[1] = (UBYTE)(startX >> 1);
    control[2] = (UBYTE)stopY;
    control[3] = (UBYTE)((startX & 1) |
                         (stopY > 255 ? 2 : 0) |
                         (startY > 255 ? 4 : 0));

    for (y = 0; y < visibleHeight; ++y) {
        const ULONG sourcePlaneBytes = (ULONG)planeBytes * (ULONG)height;
        const UBYTE* row = data + (sourceTop + y) * planeBytes;
        UWORD plane0 = 0;
        UWORD plane1 = 0;
        for (x = 0; x < 16; ++x) {
            const int logicalX = logicalStartX + x;
            const int sourceX = flipX ? width - 1 - (cropX + x)
                                      : cropX + x;
            if (logicalX < visibleLeft || logicalX >= visibleRight)
                continue;
            if (sourceX < 0 || sourceX >= width)
                continue;
            const UBYTE mask = (UBYTE)(0x80u >> (sourceX & 7));
            if (row[sourceX >> 3] & mask)
                plane0 |= (UWORD)(0x8000u >> x);
            if (row[sourcePlaneBytes + (sourceX >> 3)] & mask)
                plane1 |= (UWORD)(0x8000u >> x);
        }
        destination[2 + y * 2] = plane0;
        destination[3 + y * 2] = plane1;
    }
    destination[2 + visibleHeight * 2] = 0;
    destination[3 + visibleHeight * 2] = 0;
    return 1;
}

int amigaRendererResolveSpritePart(AmigaResolvedSpritePart* output,
    const UBYTE* pack, const UBYTE* end, UWORD sprite, UWORD frame, unsigned part, int flip) {
    output->record = findAsset(pack, end, 63000 + sprite, frame*8 + (flip ? 4 : 0) + part);
    output->pack = pack;
    output->end = end;
    output->partCount = output->record ? readWord(output->record+14) >> 8 : 0;
    return output->record != 0 && output->partCount != 0;
}

int amigaRendererDrawResolvedSpritePart(const AmigaResolvedSpritePart* prepared,
    int x, int y, UWORD* destination, unsigned height) {
    if (!prepared->record || !prepared->partCount) return 0;
    return buildHardwareSpritePart(prepared->record, prepared->pack, prepared->end,
        0, 0, 0, x, y, 0, destination, height);
}

int amigaRendererBuildHardwareSpritePart(const UBYTE* pack, const UBYTE* end,
    UWORD sprite, UWORD frame, unsigned part, int x, int y, int flip,
    UWORD* destination, unsigned height) {
    const UBYTE* prepared = findAsset(pack, end, 63000 + sprite, frame*8 + (flip ? 4 : 0) + part);
    return buildHardwareSpritePart(prepared, pack, end, sprite, frame, part,
        x, y, flip, destination, height);
}

int amigaRendererBuildHardwareSprite(const UBYTE* pack, const UBYTE* packEnd,
                                     UWORD sprite, UWORD frame,
                                     int anchorX, int anchorY, int flipX,
                                     UWORD* destination,
                                     unsigned destinationHeight) {
    return amigaRendererBuildHardwareSpritePart(
        pack, packEnd, sprite, frame, 0,
        anchorX, anchorY, flipX, destination, destinationHeight);
}

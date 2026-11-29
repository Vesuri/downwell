#include "AmigaSplashCache.h"
#include "core/DwapPack.h"
#include "framework/AmigaHardware.h"
#include "framework/Bitmap.h"

namespace {
using downwell::DwapPack;
using downwell::readBE16;
using downwell::readBE32;

enum {
    blankFrame,
    devolverFrame,
    controlsFrame
};

bool draw(Bitmap& destination, const UBYTE* pack, const UBYTE* end,
          UWORD sprite, UWORD frame, int anchorX, int anchorY) {
    const UBYTE* record = DwapPack::find(pack, end, sprite, frame);
    if (!record) return false;
    const int originX = (WORD)readBE16(record + 4);
    const int originY = (WORD)readBE16(record + 6);
    const int width = readBE16(record + 8);
    const int height = readBE16(record + 10);
    const int dataWidth = readBE16(record + 12);
    const ULONG planeBytes = (ULONG)(dataWidth >> 3) * height;
    const UBYTE* data = pack + readBE32(record + 16);
    if (data < pack || data + readBE32(record + 20) > end) return false;
    int left = anchorX - originX, top = anchorY - originY;
    int sourceX = 0, sourceY = 0, drawWidth = width, drawHeight = height;
    if (left < 0) { sourceX = -left; drawWidth += left; left = 0; }
    if (top < 0) { sourceY = -top; drawHeight += top; top = 0; }
    if (left + drawWidth > destination.width)
        drawWidth = destination.width - left;
    if (top + drawHeight > destination.height)
        drawHeight = destination.height - top;
    if (drawWidth <= 0 || drawHeight <= 0) return true;
    /*
     * Startup screens are composed once, so their generated records are
     * padded to make the destination word-aligned.  Do not silently fall
     * back to a shifted masked blit here: its B-channel carry crosses rows
     * on OCS and produces the stray pixels seen after @KISSAKOLME.
     */
    if ((left & 15) != 0 || sourceX != 0)
        return false;
    Bitmap source((void*)data, width, height, 2, false, false, dataWidth);
    Bitmap mask((void*)(data + planeBytes * 2), width, height, 1,
                false, false, dataWidth);
    destination.copyWithMask(source, mask, (UWORD)left, (UWORD)top,
                             (UWORD)sourceX, (UWORD)sourceY,
                             (UWORD)sourceX, (UWORD)sourceY,
                             (UWORD)drawWidth, (UWORD)drawHeight);
    return true;
}

bool buildDitherTiles(UBYTE* destination, const UBYTE* pack,
                      const UBYTE* end) {
    for (unsigned frame = 0; frame < amigaSplashDitherFrameCount; ++frame) {
        const UBYTE* record = DwapPack::find(pack, end, 733, (UWORD)frame);
        if (!record || readBE16(record + 8) != 8 || readBE16(record + 10) != 8 ||
            readBE16(record + 12) != 16)
            return false;
        const UBYTE* data = pack + readBE32(record + 16);
        const ULONG dataBytes = readBE32(record + 20);
        if (data < pack || data + dataBytes > end || dataBytes < 48)
            return false;
        const UBYTE* sourceMask = data + 32;
        UBYTE* tile = destination + frame * amigaSplashDitherTileBytes;
        for (unsigned y = 0; y < amigaSplashDitherTileHeight; ++y) {
            const UBYTE mask = sourceMask[y * 2];
            UBYTE* row = tile + y * amigaSplashBytesPerRow;
            for (unsigned x = 0; x < amigaSplashVisibleWidth / 8; ++x)
                row[x] = mask;
            row[20] = 0;
            row[21] = 0;
        }
    }
    return true;
}

} // namespace

bool amigaBuildSplashCache(const UBYTE* pack, const UBYTE* packEnd,
                           UBYTE* cache, UBYTE* wideCredits) {
    for (int frame = 0; frame < amigaSplashFrameCount; ++frame) {
        Bitmap bitmap(cache + frame * amigaSplashFrameBytes,
                      amigaSplashWidth, amigaSplashHeight, 2, false);
        bitmap.clear();
    }
    Bitmap devolver(cache + devolverFrame * amigaSplashFrameBytes,
                    amigaSplashWidth, amigaSplashHeight, 2, false);
    Bitmap controls(cache + controlsFrame * amigaSplashFrameBytes,
                    amigaSplashWidth, amigaSplashHeight, 2, false);
    Bitmap credits(wideCredits, 380, amigaSplashHeight, 2, false, false, 384);
    credits.clear();
    if (!draw(devolver, pack, packEnd, 696, 0, 80, 140) ||
        !draw(controls, pack, packEnd, 695, 0, 80, 140) ||
        !draw(credits, pack, packEnd, 65200, 0, 190, 130) ||
        !draw(credits, pack, packEnd, 65201, 0, 190, 150) ||
        !draw(credits, pack, packEnd, 65202, 0, 278, 200) ||
        !draw(credits, pack, packEnd, 65203, 0, 278, 210) ||
        !draw(credits, pack, packEnd, 65204, 0, 102, 200) ||
        !draw(credits, pack, packEnd, 65205, 0, 102, 210))
        return false;
    AmigaHardware::blitterDrain();
    return buildDitherTiles(
        cache + amigaSplashFrameBytes * amigaSplashFrameCount,
        pack, packEnd);
}

const UBYTE* amigaSplashFrame(const UBYTE* cache, int stage) {
    unsigned frame = blankFrame;
    if (stage == 2) frame = devolverFrame;
    else if (stage == 4 || stage == 5) frame = controlsFrame;
    return cache + frame * amigaSplashFrameBytes;
}

const UBYTE* amigaSplashDitherTile(const UBYTE* cache, unsigned frame) {
    if (frame >= amigaSplashDitherFrameCount)
        frame = amigaSplashDitherFrameCount - 1;
    return cache + amigaSplashFrameBytes * amigaSplashFrameCount +
           frame * amigaSplashDitherTileBytes;
}

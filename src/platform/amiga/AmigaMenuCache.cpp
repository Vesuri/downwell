#include "AmigaMenuCache.h"
#include "core/DwapPack.h"
#include "AmigaMenu.h"
#include "AmigaMenuScroll.h"
#include "framework/AmigaHardware.h"
#include "framework/Bitmap.h"
#include "AmigaRenderer.h"

namespace {
using downwell::DwapPack;
using downwell::readBE16;
using downwell::readBE32;
const UWORD alignedMenuTitleSprite = 65400;

bool drawMonochrome(Bitmap& destination, const UBYTE* pack, const UBYTE* end,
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
    if (left + drawWidth > destination.width) drawWidth = destination.width - left;
    if (top + drawHeight > destination.height) drawHeight = destination.height - top;
    if (drawWidth <= 0 || drawHeight <= 0) return true;
    /*
     * The recovered pack distinguishes white (01) from opaque black (11).
     * Using its opacity mask here turns both into white silhouettes.  Apply
     * plane zero as white, then plane one as a clear mask: white remains set,
     * source black clears earlier art in this layer, and transparency leaves
     * it untouched.  The garden assets are monochrome; red is reserved for
     * the title/player hardware sprites.
     */
    Bitmap white((void*)data, width, height, 1,
                 false, false, dataWidth);
    Bitmap black((void*)(data + planeBytes), width, height, 1,
                 false, false, dataWidth);
    destination.patternWithMask(white, (UWORD)left, (UWORD)top,
                                (UWORD)sourceX, (UWORD)sourceY,
                                (UWORD)drawWidth, (UWORD)drawHeight, 0xffff);
    destination.patternWithMask(black, (UWORD)left, (UWORD)top,
                                (UWORD)sourceX, (UWORD)sourceY,
                                (UWORD)drawWidth, (UWORD)drawHeight, 0x0000);
    return true;
}
}

bool amigaDrawMenuSprite(Bitmap& destination, const UBYTE* pack, const UBYTE* end,
                         UWORD sprite, UWORD frame, int anchorX, int anchorY) {
    return drawMonochrome(destination, pack, end, sprite, frame, anchorX, anchorY);
}

bool amigaRenderMenuCache(const AmigaMenuDrawList& list,
                          const UBYTE* pack, const UBYTE* packEnd,
                          UBYTE* foreground, UBYTE* background,
                          UBYTE* entry) {
    Bitmap foregroundBitmap(foreground, amigaMenuCacheWidth,
                            amigaMenuCacheHeight, 1, false);
    Bitmap backgroundBitmap(background, amigaMenuCacheWidth,
                            amigaMenuCacheHeight, 1, false);
    Bitmap entryBitmap(entry, amigaMenuEntryWidth,
                       amigaMenuEntryHeight, 1, false);
    // W1.29: gameplay reuses these planes (staging ring, HUD and overlay
    // banks), so a garden after a run must not draw over its leftovers.
    // The entry plane is taller than one blit (1,024 rows): two halves.
    foregroundBitmap.clear(0, 0, 0, 0);
    backgroundBitmap.clear(0, 0, 0, 0);
    entryBitmap.clear(0, 0, amigaMenuEntryWidth, amigaMenuEntryHeight / 2);
    entryBitmap.clear(0, amigaMenuEntryHeight / 2, amigaMenuEntryWidth, amigaMenuEntryHeight / 2);
    AmigaHardware::blitterDrain(); // the clears are queued; the draws may be the CPU's
    for (unsigned i = 0; i < list.count; ++i) {
        const AmigaMenuDrawItem& item = list.items[i];
        // W1.16: objGrass sways and is laid down by bullets; the garden
        // draws it over the composed frame (AmigaGardenScene::drawGrass).
        if (item.objectId == 313) continue;
        if (item.objectId == 312) {
            if (!drawMonochrome(backgroundBitmap, pack, packEnd,
                                (UWORD)item.spriteId, (UWORD)item.frame,
                                120, 129))
                return false;
        } else {
            if (!drawMonochrome(foregroundBitmap, pack, packEnd,
                                (UWORD)item.spriteId, (UWORD)item.frame,
                                item.x, item.y - amigaMenuCacheWorldY) ||
                !drawMonochrome(entryBitmap, pack, packEnd,
                                (UWORD)item.spriteId, (UWORD)item.frame,
                                item.x - amigaMenuEntryWorldX, item.y))
                return false;
        }
    }
    AmigaHardware::blitterDrain();
    return true;
}

bool amigaRenderMenuTitle(UWORD frame,
                          const UBYTE* pack, const UBYTE* packEnd,
                          UBYTE* foreground, UBYTE* entry) {
    Bitmap foregroundBitmap(foreground, amigaMenuCacheWidth,
                            amigaMenuCacheHeight, 1, false);
    Bitmap entryBitmap(entry, amigaMenuEntryWidth,
                       amigaMenuEntryHeight, 1, false);

    /*
     * sprTitleFade is scenery.  Its 128x32 frame is centred on world
     * (328,429), so keep it in both immutable scrolling views rather than
     * spending seven hardware sprites on it.  Frame zero was not displayed
     * by the original menu path and therefore means clear the title area.
     */
    foregroundBitmap.clear(264, 129, 128, 32);
    entryBitmap.clear(264 - amigaMenuEntryWorldX, 413, 128, 32);
    if (frame != 0 &&
        (!drawMonochrome(foregroundBitmap, pack, packEnd,
                         alignedMenuTitleSprite, frame,
                         328, 145) ||
         !drawMonochrome(entryBitmap, pack, packEnd, alignedMenuTitleSprite, frame,
                         328 - amigaMenuEntryWorldX, 429)))
        return false;
    AmigaHardware::blitterDrain();
    return true;
}

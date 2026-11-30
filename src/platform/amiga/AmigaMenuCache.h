#ifndef DOWNWELL_PLATFORM_AMIGA_MENU_CACHE_H
#define DOWNWELL_PLATFORM_AMIGA_MENU_CACHE_H

#include <exec/types.h>

struct AmigaMenuDrawList;
class Bitmap;

// One monochrome front-pack frame at its anchor: white sets the layer,
// opaque black clears it, transparency leaves it (the caches' rule).
bool amigaDrawMenuSprite(Bitmap& destination, const UBYTE* pack, const UBYTE* end,
                         UWORD sprite, UWORD frame, int anchorX, int anchorY);

bool amigaRenderMenuCache(const AmigaMenuDrawList& list,
                          const UBYTE* pack, const UBYTE* packEnd,
                          UBYTE* foreground, UBYTE* background,
                          UBYTE* entry);

bool amigaRenderMenuTitle(UWORD frame,
                          const UBYTE* pack, const UBYTE* packEnd,
                          UBYTE* foreground, UBYTE* entry);

#endif

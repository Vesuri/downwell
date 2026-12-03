#ifndef DOWNWELL_AMIGA_HUD_SCRATCH_H
#define DOWNWELL_AMIGA_HUD_SCRATCH_H
#include "AmigaRenderer.h"
#include "AmigaMemoryCopy.h"

// W1.26, W1.28: overlays that repaint part of the fixed HUD layer (PF2)
// every few frames compose the change in a scratch copy of the layer and then
// copy only its pixels over the shown layer, as the pause menus do. A fill
// followed by the art, drawn on the shown layer, lets the beam show the
// filled state: the shop's transparent clear exposed the room under the item
// preview and the results' black bands flickered. The scratch has the HUD's
// layout; the blitter cannot reach it in Fast RAM, so it is drawn by the CPU.
struct AmigaHudScratch {
    static constexpr unsigned bytes = downwellLayerBytes;
    // A renderer that draws into scratch instead of the HUD layer.
    static AmigaRenderer offscreen(const AmigaRenderer& renderer, UBYTE* scratch) {
        AmigaRenderer off = renderer;
        if (off.target == renderer.hud) off.target = scratch;
        off.hud = scratch;
        off.blitterEnabled = 0;
        return off;
    }
    // Both planes' pixels [left, right) x [top, bottom), in layer x. Pixels
    // outside the columns keep their own writers. The caller retires blits.
    static void copy(const UBYTE* from, UBYTE* to, int left, int top, int right, int bottom) {
        if (left >= right || top >= bottom) return;
        const unsigned first = unsigned(left) >> 3, last = unsigned(right - 1) >> 3;
        const UBYTE firstMask = UBYTE(0xffu >> (left & 7));
        const UBYTE lastMask = UBYTE(0xffu << (7 - ((right - 1) & 7)));
        for (unsigned plane = 0; plane < 2; ++plane)
            for (int y = top; y < bottom; ++y) {
                const ULONG row = plane * ULONG(downwellPlaneBytes) + ULONG(y) * downwellBytesPerPlaneLine;
                const UBYTE* f = from + row; UBYTE* t = to + row;
                if (first == last) {
                    const UBYTE mask = UBYTE(firstMask & lastMask);
                    t[first] = UBYTE((t[first] & ~mask) | (f[first] & mask));
                    continue;
                }
                t[first] = UBYTE((t[first] & ~firstMask) | (f[first] & firstMask));
                // Both layers share the row offsets: longword moves (W3.12).
                if (last > first + 1) downwellMemoryCopy(t + first + 1, f + first + 1, last - first - 1);
                t[last] = UBYTE((t[last] & ~lastMask) | (f[last] & lastMask));
            }
    }
};
#endif

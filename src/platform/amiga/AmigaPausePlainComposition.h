#ifndef DOWNWELL_AMIGA_PAUSE_PLAIN_COMPOSITION_H
#define DOWNWELL_AMIGA_PAUSE_PLAIN_COMPOSITION_H
// Verification only (the host test and PAUSE_VERIFY=1): the pause screens'
// composition before W1.40, every sprDitherFade tile and every outline
// shift drawn, as the oracle of AmigaPauseOverlay's.
#include "AmigaPauseOverlay.h"

struct AmigaPausePlainComposition {
    struct Sink {
        AmigaRenderer* r; AmigaPauseOverlay::Packs p;
        void dither(int f, int x, int y) { amigaRendererDrawAsset(r, p.pause, p.pauseEnd, 733, UWORD(f), downwellPlayfieldX + x, y, 0); }
        void blackRect(int x, int y, int w, int h) { amigaRendererFillRect(r, downwellPlayfieldX + x, y, w, h, 3); }
        void progress(int x, int y) { amigaRendererDrawAsset(r, p.pause, p.pauseEnd, 402, 0, downwellPlayfieldX + x, y, 0); }
        void line(int x, int y, int w, bool white) { if (w > 0) amigaRendererFillRect(r, downwellPlayfieldX + x, y, w, 1, white ? 1 : 2); }
        void sprite(int id, int f, int x, int y) {
            int bx, by, bw, bh;
            if (!p.game || !amigaRendererAssetBounds(p.game, p.gameEnd, UWORD(id), UWORD(f), 0, 0, 0, &bx, &by, &bw, &bh)) return;
            amigaRendererDrawAsset(r, p.game, p.gameEnd, UWORD(id), UWORD(f), downwellPlayfieldX + x, y, 0);
        }
        void glyphs(const char* s, int x, int y, int halign, unsigned pen) {
            while (*s) {
                const char* end = s;
                while (*end && *end != '#') ++end;
                const int width = 8 * int(end - s);
                int left = halign < 0 ? x : halign == 0 ? x - width / 2 : x - width;
                for (const char* c = s; c < end; ++c, left += 8)
                    if (*c > ' ' && *c < 127)
                        amigaRendererDrawAssetPen(r, p.pause, p.pauseEnd, UWORD(64800 + unsigned(*c)), 0,
                                                  downwellPlayfieldX + left, y, 0, pen);
                s = *end ? end + 1 : end;
                y += 12;
            }
        }
        void text(const char* s, int x, int y, int halign, downwell::PauseMenu::Kind kind) {
            using K = downwell::PauseMenu::Kind;
            if (!s) return;
            if (kind == K::borderBlack || kind == K::borderRed) {
                glyphs(s, x + 1, y, halign, 3); glyphs(s, x - 1, y, halign, 3);
                glyphs(s, x, y + 1, halign, 3); glyphs(s, x, y - 1, halign, 3);
            }
            glyphs(s, x, y, halign, kind == K::red || kind == K::borderRed ? 2 : 1);
        }
    };
    // The whole well of scratch, a copy of the shown layer.
    static void compose(const AmigaRenderer& renderer, UBYTE* scratch, const AmigaPauseOverlay::Packs& packs,
                        downwell::PauseMenu& menu, const downwell::PauseMenu::View& view) {
        AmigaRenderer off = renderer;
        off.blitterEnabled = 0;
        amigaRendererSetClipRect(&off, downwellPlayfieldX, 0, 160, 284);
        off.hud = off.target = scratch;
        amigaRendererFillRect(&off, downwellPlayfieldX, 0, 160, 284, 0);
        Sink sink{&off, packs};
        (void)menu.draw(sink, view);
    }
};
#endif

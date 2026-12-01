#ifndef DOWNWELL_AMIGA_RESULTS_BACKDROP_H
#define DOWNWELL_AMIGA_RESULTS_BACKDROP_H
#include "AmigaRenderer.h"
#include "core/DeathResultsBackdrop.h"

// W1.27: DeathMenu's backdrop on the fixed HUD layer (drawDeathResultsBackdrop):
// sprDitherFade 733 frame 5 tiled from the room origin, frames 0-7 in two
// bands, the black panel and the GAME OVER title. draw() sends every tile
// through the renderer (about 1100 for the whole well) and stays the oracle.
// Apart from the title every row repeats every eight pixels, so compose()
// builds each row's eight-pixel pattern from the tiles' rows, read back once
// by prepare(), and writes it as whole bytes: a scratch layer drawn by the
// CPU (AmigaHudScratch) composes the well in a few milliseconds instead of
// hundreds.
class AmigaResultsBackdrop {
public:
    static constexpr unsigned ditherSprite = 733, titleSprite = 65300;

    // The well's rows [top, bottom): pen 0, then the tiles and the panel
    // (tiles) and the title (title), clipped to those rows.
    static void draw(AmigaRenderer* renderer, const UBYTE* pack, const UBYTE* end,
                     int offset, int viewX, int viewY, int top, int bottom,
                     bool tiles = true, bool title = true) {
        UBYTE* saved = renderer->target;
        amigaRendererSetClipRect(renderer, downwellPlayfieldX, top, downwellPlayfieldWidth, bottom - top);
        renderer->target = renderer->hud;
        if (tiles) amigaRendererFillRect(renderer, downwellPlayfieldX, top, downwellPlayfieldWidth, bottom - top, 0);
        struct Sink {
            AmigaRenderer* renderer; const UBYTE* pack; const UBYTE* end; bool drawTiles, drawTitle;
            void sprite(int frame, int x, int y) {
                if (drawTiles) amigaRendererDrawAsset(renderer, pack, end, ditherSprite, UWORD(frame),
                    downwellPlayfieldX + x, y, 0);
            }
            void blackRect(int x, int y, int w, int h) {
                if (drawTiles) amigaRendererFillRect(renderer, downwellPlayfieldX + x, y, w, h, 3);
            }
            void title(int x, int y, bool black) {
                if (drawTitle) amigaRendererDrawAssetPen(renderer, pack, end, titleSprite, 0,
                    downwellPlayfieldX + x, y, 0, black ? 3 : 1);
            }
        } sink{renderer, pack, end, tiles, title};
        downwell::drawDeathResultsBackdrop(sink, offset, viewX, viewY, top, bottom);
        amigaRendererClearClipRect(renderer);
        renderer->target = saved;
    }

    // Read the eight tiles back through a renderer whose HUD layer is a
    // scratch layer drawn by the CPU. Overwrites its rows 0-23; false (and
    // compose() unavailable) unless every frame is an 8x8 tile at its anchor.
    bool prepare(AmigaRenderer* scratch, const UBYTE* pack, const UBYTE* end) {
        ready_ = false;
        enum { x = 112, y = 8, byte = x / 8 };
        UBYTE* saved = scratch->target;
        amigaRendererSetClipRect(scratch, x - 8, 0, 24, 24);
        scratch->target = scratch->hud;
        bool good = true;
        for (unsigned frame = 0; frame < 8 && good; ++frame) {
            int bx, by, bw, bh;
            if (!amigaRendererAssetBounds(pack, end, ditherSprite, UWORD(frame), x, y, 0, &bx, &by, &bw, &bh) ||
                bx != x || by != y || bw != 8 || bh != 8) { good = false; break; }
            UBYTE shown[2][2][8];
            for (unsigned background = 0; background < 2; ++background) {
                amigaRendererFillRect(scratch, x - 8, 0, 24, 24, background ? 3 : 0);
                amigaRendererDrawAsset(scratch, pack, end, ditherSprite, UWORD(frame), x, y, 0);
                for (unsigned plane = 0; plane < 2; ++plane)
                    for (unsigned row = 0; row < 8; ++row)
                        shown[background][plane][row] = scratch->hud[plane * ULONG(downwellPlaneBytes) +
                            ULONG(y + row) * downwellBytesPerPlaneLine + byte];
            }
            for (unsigned row = 0; row < 8; ++row) {
                // A drawn pixel shows the same pens over both backgrounds.
                const UBYTE mask = UBYTE(~((shown[0][0][row] ^ shown[1][0][row]) |
                                           (shown[0][1][row] ^ shown[1][1][row])));
                tiles_[frame].mask[row] = mask;
                tiles_[frame].plane[0][row] = UBYTE(shown[0][0][row] & mask);
                tiles_[frame].plane[1][row] = UBYTE(shown[0][1][row] & mask);
            }
        }
        amigaRendererClearClipRect(scratch);
        scratch->target = saved;
        ready_ = good;
        return good;
    }
    bool ready() const { return ready_; }
    void invalidate() { ready_ = false; }

    // draw(tiles only) of rows [top, bottom) into a layer with the HUD's
    // layout; the well's columns only.
    void compose(UBYTE* layer, int viewX, int viewY, int top, int bottom) const {
        if (top < 0) top = 0;
        if (bottom > downwellDisplayHeight) bottom = downwellDisplayHeight;
        const unsigned phaseX = unsigned(((viewX % 8) + 8) % 8);
        const unsigned phaseY = unsigned(((viewY % 8) + 8) % 8);
        enum { first = downwellPlayfieldX / 8, last = (downwellPlayfieldX + downwellPlayfieldWidth - 1) / 8 };
        const UBYTE firstMask = UBYTE(0xffu >> (downwellPlayfieldX % 8));
        const UBYTE lastMask = UBYTE(0xffu << (7 - (downwellPlayfieldX + downwellPlayfieldWidth - 1) % 8));
        // Patterns are kept in well x (bit 7 at x = 0 mod 8).
        const unsigned layerTurn = unsigned(downwellPlayfieldX % 8);
        for (int y = top; y < bottom; ++y) {
            UBYTE p[2] = {0, 0};
            // The tiled frame 5 starts at -phase: tile column c sits at x = c - phaseX.
            over(p, tiles_[5], (unsigned(y) + phaseY) & 7, phaseX);
            for (int i = 0; i <= 7; ++i) {
                if (y >= 96 - i * 8 && y < 104 - i * 8) over(p, tiles_[i], unsigned(y - (96 - i * 8)), 0);
                if (y >= 208 + i * 8 && y < 216 + i * 8) over(p, tiles_[i], unsigned(y - (208 + i * 8)), 0);
            }
            if (y >= 80 && y < 80 + 129) p[0] = p[1] = 0xff; // the black panel, pen 3
            for (unsigned plane = 0; plane < 2; ++plane) {
                // Layer pixel X holds well x = X - 110: rotate into layer bytes.
                const UBYTE b = rotateRight(p[plane], layerTurn);
                UBYTE* row = layer + plane * ULONG(downwellPlaneBytes) + ULONG(y) * downwellBytesPerPlaneLine;
                row[first] = UBYTE((row[first] & ~firstMask) | (b & firstMask));
                for (unsigned i = first + 1; i < last; ++i) row[i] = b;
                row[last] = UBYTE((row[last] & ~lastMask) | (b & lastMask));
            }
        }
    }

private:
    struct Tile { UBYTE mask[8], plane[2][8]; };
    static UBYTE rotateLeft(UBYTE v, unsigned n) { n &= 7; return n ? UBYTE((v << n) | (v >> (8 - n))) : v; }
    static UBYTE rotateRight(UBYTE v, unsigned n) { n &= 7; return n ? UBYTE((v >> n) | (v << (8 - n))) : v; }
    // Tile row `row` over the pattern, its column c at well x = c - shift.
    static void over(UBYTE (&p)[2], const Tile& tile, unsigned row, unsigned shift) {
        const UBYTE mask = rotateLeft(tile.mask[row], shift);
        p[0] = UBYTE((p[0] & ~mask) | rotateLeft(tile.plane[0][row], shift));
        p[1] = UBYTE((p[1] & ~mask) | rotateLeft(tile.plane[1][row], shift));
    }
    Tile tiles_[8] = {};
    bool ready_ = false;
};
#endif

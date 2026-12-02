#ifndef DOWNWELL_AMIGA_PAUSE_OVERLAY_H
#define DOWNWELL_AMIGA_PAUSE_OVERLAY_H
#include "AmigaRenderer.h"
#include "core/PauseMenu.h"
#include <cstring>

// W1.10: objPauseMenu and its sub-menus on the fixed PF2 layer, above the
// frozen world and hardware sprites. PF2 pens: 1 white, 2 red, 3 opaque
// black, 0 transparent. Text uses the pause bank's font-2 masks at
// 64800 + code (eight-pixel advances, top-left origins); the PALETTE
// screen's runner and gem come from the resident game bank. Each change is
// composed by the CPU in a scratch copy of the HUD layer; publish() then
// copies the well's pixels over the shown layer, so the well never passes
// through an empty (transparent) state while the beam is drawing it.
//
// W1.40: a screen's backdrop (its fill, sprDitherFade bands and black
// panel) depends only on the screen, so it is drawn once per screen into a
// second scratch layer and copied under each change. The dither bands are
// 8x8 tiles every eight pixels, so each band row is one byte along the
// well. Glyphs are resolved once into rows; outlined text paints each
// glyph's black outline in one pass (the union of its four one-pixel
// shifts), then the glyph, as draw_text's four outline passes and text pass
// did. The caller publishes right after the VBlank that follows a compose:
// the copy runs row by row, both planes, well ahead of the beam.
class AmigaPauseOverlay {
public:
    struct Packs { const UBYTE *pause, *pauseEnd, *game, *gameEnd; };
    static constexpr unsigned glyphBase = 64800;

private:
    // The font's glyphs (codes 33..126) as rows for paint(), resolved from
    // the pause bank on first use.
    struct CachedGlyph {
        WORD left, top;   // the rows' bit 15 column and first row, from the anchor
        UBYTE height, state;
        UWORD rows[24];   // opaque pixels, the glyph's left pixel at bit 14
    };
    enum : UBYTE { unresolved, exact, drawn, absent };
    static constexpr unsigned firstCode = 33, codeCount = 94;
    struct GlyphCache { const UBYTE* pack; CachedGlyph glyphs[codeCount]; };
public:
    // The composed layer, the backdrop's layer, then the glyph cache.
    static constexpr unsigned scratchBytes = 2 * downwellLayerBytes + unsigned(sizeof(GlyphCache));
    // Seed the scratch layer from the shown HUD (side columns included).
    // The caller retires blits first.
    static void begin(const AmigaRenderer* renderer, UBYTE* scratch) {
        std::memcpy(scratch, renderer->hud, downwellLayerBytes);
        glyphCache(scratch)->pack = nullptr;
        backdropScreen() = -1;
    }
    // Recompose the well. The caller retires blits first.
    static void compose(AmigaRenderer* renderer, UBYTE* scratch, const Packs& packs,
                        downwell::PauseMenu& menu, const downwell::PauseMenu::View& view) {
        UBYTE* backdrop = scratch + downwellLayerBytes;
        AmigaRenderer off = *renderer;
        off.blitterEnabled = 0;
        // SetClipRect selects the world layer: retarget the HUD after it.
        amigaRendererSetClipRect(&off, downwellPlayfieldX, 0, 160, 284);
        AmigaRenderer back = off;
        off.hud = off.target = scratch;
        back.hud = back.target = backdrop;
        const bool cached = backdropScreen() == int(menu.screen);
        if (!cached) fillWell(backdrop, 0, downwellDisplayHeight, 0);
        Sink sink{&off, &back, packs, cached ? Sink::skipBackdrop : Sink::drawBackdrop, scratch, backdrop,
                  glyphCache(scratch)};
        (void)menu.draw(sink, view);
        if (sink.mode != Sink::content) {
            // A screen without a backdrop: the well is the fill alone.
            backdropScreen() = -1;
            return;
        }
        backdropScreen() = sink.backdropValid ? int(menu.screen) : -1;
    }
    // Copy the composed well over the shown layer, row by row with both
    // planes, top to bottom. Call it just after a VBlank.
    static void publish(AmigaRenderer* renderer, const UBYTE* scratch) {
        copyWell(scratch, renderer->hud);
    }
    // Resume: give the well back to the HUD's own overlays (empty PF2).
    static void clear(AmigaRenderer* renderer) {
        UBYTE* saved = renderer->target;
        renderer->target = renderer->hud;
        amigaRendererClearClipRect(renderer);
        amigaRendererFillRect(renderer, downwellPlayfieldX, 0, 160, 284, 0);
        renderer->target = saved;
    }
    // Everything the composed screen depends on except the palette
    // screen's runner animation.
    struct Key {
        int screen = -1, cursor = 0, powan = 0, whole = 0, whole2 = 0, powanx = 0, confirm = 0;
        unsigned shader = 0, gain = 0; bool noBgm = false, timer = false;
        bool operator==(const Key& o) const {
            return screen == o.screen && cursor == o.cursor && powan == o.powan && whole == o.whole &&
                whole2 == o.whole2 && powanx == o.powanx && confirm == o.confirm && shader == o.shader &&
                gain == o.gain && noBgm == o.noBgm && timer == o.timer;
        }
        bool operator!=(const Key& o) const { return !(*this == o); }
    };
    static Key key(const downwell::PauseMenu& m, const downwell::SaveFile& s) {
        Key k;
        k.screen = int(m.screen); k.cursor = m.cursor; k.powan = m.powan(); k.whole = m.wholePowan;
        k.whole2 = m.wholePowan2; k.powanx = m.powanx; k.confirm = int(m.confirmType);
        k.shader = s.shader; k.gain = s.masterGainTenths; k.noBgm = s.noBgm; k.timer = s.showTimer;
        return k;
    }

    // The well's pixels [110, 270) of every row, from one layer to another:
    // per row and plane the longs at bytes 12..35, the first and last
    // masked (byte 13 holds x 104..111, byte 33 x 264..271).
    static void copyWell(const UBYTE* from, UBYTE* to) {
        static_assert(downwellPlayfieldX == 110 && downwellPlayfieldWidth == 160 &&
                      downwellBytesPerPlaneLine == 48 && downwellPlaneBytes % 4 == 0, "the well's bytes 13..33");
        for (unsigned i = 0; i < 2 * downwellDisplayHeight; ++i) {
            const unsigned row = i * downwellBytesPerPlaneLine;
            const UBYTE* f = from + row; UBYTE* t = to + row;
            store(t + 12, (load(t + 12) & ~firstWellBits) | (load(f + 12) & firstWellBits));
            store(t + 16, load(f + 16)); store(t + 20, load(f + 20));
            store(t + 24, load(f + 24)); store(t + 28, load(f + 28));
            store(t + 32, (load(t + 32) & ~lastWellBits) | (load(f + 32) & lastWellBits));
        }
    }
    // pen over the well's pixels of rows [top, bottom).
    static void fillWell(UBYTE* layer, unsigned top, unsigned bottom, unsigned pen) {
        for (unsigned plane = 0; plane < 2; ++plane) {
            const ULONG v = pen >> plane & 1u ? 0xffffffffUL : 0;
            for (unsigned y = top; y < bottom; ++y) {
                UBYTE* t = layer + plane * downwellPlaneBytes + y * downwellBytesPerPlaneLine;
                store(t + 12, (load(t + 12) & ~firstWellBits) | (v & firstWellBits));
                store(t + 16, v); store(t + 20, v); store(t + 24, v); store(t + 28, v);
                store(t + 32, (load(t + 32) & ~lastWellBits) | (v & lastWellBits));
            }
        }
    }

private:
    // The well's bits of the longs at bytes 12 and 32 (bit 31 leftmost).
    static constexpr ULONG firstWellBits = 0x0003ffffUL, lastWellBits = 0xfffc0000UL;
    // Big-endian longs at even addresses (the 68020 reads them directly).
    static ULONG load(const UBYTE* p) {
#if defined(__m68k__)
        typedef ULONG __attribute__((may_alias, aligned(2))) Long;
        return *reinterpret_cast<const Long*>(p);
#else
        return ULONG(p[0]) << 24 | ULONG(p[1]) << 16 | ULONG(p[2]) << 8 | p[3];
#endif
    }
    static void store(UBYTE* p, ULONG v) {
#if defined(__m68k__)
        typedef ULONG __attribute__((may_alias, aligned(2))) Long;
        *reinterpret_cast<Long*>(p) = v;
#else
        p[0] = UBYTE(v >> 24); p[1] = UBYTE(v >> 16); p[2] = UBYTE(v >> 8); p[3] = UBYTE(v);
#endif
    }
    static int& backdropScreen() { static int screen = -1; return screen; }
    static GlyphCache* glyphCache(UBYTE* scratch) {
        static_assert(2 * downwellLayerBytes % 4 == 0, "the cache's alignment");
        return reinterpret_cast<GlyphCache*>(scratch + 2 * downwellLayerBytes);
    }

    struct Sink {
        enum Mode { drawBackdrop, skipBackdrop, content };
        AmigaRenderer* renderer;  // the composed layer
        AmigaRenderer* backdrop;  // the backdrop's layer
        Packs packs;
        Mode mode;
        UBYTE* scratch;
        UBYTE* backdropLayer;
        GlyphCache* cache;
        bool backdropValid = false;
        int tiles = -1; // the dither tiles are 8x8 from their anchors: -1 unknown, 0, 1
        // backdrop() and the palette screen tile each band with one
        // sprDitherFade frame every eight pixels from x 0 to 160. With 8x8
        // tiles the columns never overlap and every byte of a band's row is
        // the same: the band is applied along whole rows at its x 0 call,
        // in the draws' order.
        void dither(int frame, int x, int y) {
            if (mode == skipBackdrop) return;
            AmigaRenderer* target = mode == drawBackdrop ? backdrop : renderer;
            if (tiles < 0) tiles = tiledDither() ? 1 : 0;
            if (!tiles) {
                amigaRendererDrawAsset(target, packs.pause, packs.pauseEnd, 733, UWORD(frame),
                                       downwellPlayfieldX + x, y, 0);
                return;
            }
            if (x == 0) band(target->target, frame, y);
        }
        bool tiledDither() const {
            for (unsigned frame = 0; frame < 8; ++frame) {
                int ox, oy, w, h, planeBytes;
                if (!amigaRendererAssetPixels(packs.pause, packs.pauseEnd, 733, UWORD(frame),
                        &ox, &oy, &w, &h, &planeBytes) || ox || oy || w != 8 || h != 8 || planeBytes != 2) return false;
            }
            return true;
        }
        void band(UBYTE* layer, int frame, int y) {
            static_assert(downwellPlayfieldX % 8 == 6, "a byte starts at tile column 2");
            int ox, oy, w, h, planeBytes;
            const UBYTE* data = amigaRendererAssetPixels(packs.pause, packs.pauseEnd, 733, UWORD(frame),
                &ox, &oy, &w, &h, &planeBytes);
            if (!data) return;
            const auto aligned = [](unsigned b) { return ULONG(((b << 2) | (b >> 6)) & 0xffu) * 0x01010101UL; };
            for (int r = 0; r < 8; ++r) {
                const int row = y + r;
                if (row < 0 || row >= int(downwellDisplayHeight)) continue;
                const ULONG low = aligned(data[2 * r]), high = aligned(data[2 * (8 + r)]);
                const ULONG opaque = low | high;
                if (!opaque) continue;
                UBYTE* t = layer + unsigned(row) * downwellBytesPerPlaneLine;
                for (unsigned plane = 0; plane < 2; ++plane, t += downwellPlaneBytes) {
                    const ULONG v = plane ? high : low;
                    const ULONG first = opaque & firstWellBits, last = opaque & lastWellBits;
                    store(t + 12, (load(t + 12) & ~first) | (v & first));
                    for (unsigned at = 16; at < 32; at += 4) store(t + at, (load(t + at) & ~opaque) | (v & opaque));
                    store(t + 32, (load(t + 32) & ~last) | (v & last));
                }
            }
        }
        // The backdrop's last draw: then the well starts as the backdrop.
        void blackRect(int x, int y, int w, int h) {
            if (mode == content) {
                amigaRendererFillRect(renderer, downwellPlayfieldX + x, y, w, h, 3);
                return;
            }
            if (mode == drawBackdrop) {
                if (x <= 0 && x + w >= 160 && y >= 0 && h > 0 && y + h <= int(downwellDisplayHeight))
                    fillWell(backdropLayer, unsigned(y), unsigned(y + h), 3);
                else amigaRendererFillRect(backdrop, downwellPlayfieldX + x, y, w, h, 3);
            }
            backdropValid = true;
            copyWell(backdropLayer, scratch);
            mode = content;
        }
        void progress(int x, int y) {
            amigaRendererDrawAsset(renderer, packs.pause, packs.pauseEnd, 402, 0,
                                   downwellPlayfieldX + x, y, 0);
        }
        void line(int x, int y, int w, bool white) {
            if (w > 0) amigaRendererFillRect(renderer, downwellPlayfieldX + x, y, w, 1, white ? 1 : 2);
        }
        void sprite(int id, int frame, int x, int y) {
            int bx, by, bw, bh;
            if (!packs.game || !amigaRendererAssetBounds(packs.game, packs.gameEnd, UWORD(id), UWORD(frame),
                    0, 0, 0, &bx, &by, &bw, &bh)) return;
            amigaRendererDrawAsset(renderer, packs.game, packs.gameEnd, UWORD(id), UWORD(frame),
                                   downwellPlayfieldX + x, y, 0);
        }
        // What lines() does with each glyph.
        enum Op { drawGlyph, outlinePass, glyphPass };
        // Each line of s (split at '#', 12 pixels apart) glyph by glyph;
        // false if a glyph lacks the one-pass outline's geometry.
        bool lines(const char* s, int x, int y, int halign, Op op, unsigned pen) {
            bool exact = true;
            while (*s) {
                const char* end = s;
                while (*end && *end != '#') ++end;
                const int width = 8 * int(end - s);
                int left = halign < 0 ? x : halign == 0 ? x - width / 2 : x - width;
                for (const char* c = s; c < end; ++c, left += 8)
                    if (*c > ' ' && *c < 127) exact = glyph(op, unsigned(*c), downwellPlayfieldX + left, y, pen) && exact;
                s = *end ? end + 1 : end;
                y += 12;
            }
            return exact;
        }
        bool glyph(Op op, unsigned code, int left, int top, unsigned pen) {
            const CachedGlyph& g = resolve(code);
            if (g.state == absent) return true; // nothing drawn, as by the draw
            if (g.state != exact) {
                if (op != drawGlyph) return false;
                amigaRendererDrawAssetPen(renderer, packs.pause, packs.pauseEnd,
                    UWORD(glyphBase + code), 0, left, top, 0, pen);
                return true;
            }
            const int x = left + g.left, y = top + g.top, height = g.height;
            if (op != outlinePass) {
                paint(x, y, g.rows, height, pen);
                return true;
            }
            UWORD outline[26];
            for (int r = -1; r <= height; ++r) {
                const UWORD above = r > 0 ? g.rows[r - 1] : 0;
                const UWORD below = r + 1 < height ? g.rows[r + 1] : 0;
                const UWORD at = r >= 0 && r < height ? g.rows[r] : 0;
                outline[r + 1] = UWORD(above | below | UWORD(at << 1) | UWORD(at >> 1));
            }
            paint(x, y - 1, outline, height + 2, 3);
            return true;
        }
        void glyphs(const char* s, int x, int y, int halign, unsigned pen) {
            (void)lines(s, x, y, halign, drawGlyph, pen);
        }
        // The glyph's opaque pixels as 16-bit rows with its left pixel at
        // bit 14, so a one-pixel outline still fits; drawn by the renderer
        // when it does not.
        const CachedGlyph& resolve(unsigned code) {
            if (cache->pack != packs.pause) {
                for (unsigned i = 0; i < codeCount; ++i) cache->glyphs[i].state = unresolved;
                cache->pack = packs.pause;
            }
            CachedGlyph& g = cache->glyphs[code - firstCode];
            if (g.state != unresolved) return g;
            int ox, oy, w, h, planeBytes;
            const UBYTE* data = amigaRendererAssetPixels(packs.pause, packs.pauseEnd,
                UWORD(glyphBase + code), 0, &ox, &oy, &w, &h, &planeBytes);
            if (!data) { g.state = absent; return g; }
            if (w < 1 || w > 14 || h > 24 || planeBytes != 2) { g.state = drawn; return g; }
            g.left = WORD(-ox - 1); g.top = WORD(-oy); g.height = UBYTE(h);
            const unsigned visible = (0xffffu << (16 - w)) & 0xffffu;
            for (int r = 0; r < h; ++r) {
                const UBYTE* a = data + 2 * r;
                const UBYTE* b = data + 2 * (h + r);
                g.rows[r] = UWORD((((unsigned(a[0] | b[0]) << 8) | unsigned(a[1] | b[1])) & visible) >> 1);
            }
            g.state = exact;
            return g;
        }
        // pen over the 16 pixels from x of rows y.. where rows[] (bit 15 = x).
        void paint(int x, int y, const UWORD* rows, int count, unsigned pen) {
            const AmigaRenderer& r = *renderer;
            int first = 0, last = count;
            if (y < r.clipY) first = r.clipY - y;
            if (y + last > r.clipY + r.clipHeight) last = r.clipY + r.clipHeight - y;
            if (first >= last) return;
            const int clipLeft = r.clipX, clipRight = r.clipX + r.clipWidth;
            const int word = x >> 4;
            const unsigned shift = unsigned(16 - (x & 15));
            const int span = word * 16; // the pair's leftmost pixel
            ULONG clip = 0xffffffffUL;
            if (clipLeft > span) clip &= clipLeft - span >= 32 ? 0 : 0xffffffffUL >> (clipLeft - span);
            if (clipRight < span + 32) clip &= clipRight <= span ? 0 : ~(0xffffffffUL >> (clipRight - span));
            if (!clip) return;
            UBYTE* p0 = r.target + (y + first) * downwellBytesPerPlaneLine + 2 * word;
            const ULONG set0 = pen & 1 ? 0xffffffffUL : 0, set1 = pen & 2 ? 0xffffffffUL : 0;
            for (int i = first; i < last; ++i, p0 += downwellBytesPerPlaneLine) {
                const ULONG m = (ULONG(rows[i]) << shift) & clip;
                if (!m) continue;
                UBYTE* p1 = p0 + downwellPlaneBytes;
                store(p0, (load(p0) & ~m) | (set0 & m));
                store(p1, (load(p1) & ~m) | (set1 & m));
            }
        }
        void outlined(const char* s, int x, int y, int halign, unsigned pen) {
            if (!lines(s, x, y, halign, outlinePass, 3)) {
                // Replacement art outside the outline's geometry.
                glyphs(s, x + 1, y, halign, 3); glyphs(s, x - 1, y, halign, 3);
                glyphs(s, x, y + 1, halign, 3); glyphs(s, x, y - 1, halign, 3);
                glyphs(s, x, y, halign, pen);
                return;
            }
            (void)lines(s, x, y, halign, glyphPass, pen);
        }
        void text(const char* s, int x, int y, int halign, downwell::PauseMenu::Kind kind) {
            if (!s) return;
            // Kind: red, white, borderBlack, borderRed. Bit 1 is the outline;
            // red is pen 2. (The m68k build compiled the two comparisons'
            // form, kind == borderBlack || kind == borderRed after the pen's
            // compares, with the outline branch inverted.)
            const unsigned k = unsigned(kind) & 3u;
            const unsigned pen = (k == 0u || k == 3u) ? 2u : 1u;
            if (k & 2u) outlined(s, x, y, halign, pen);
            else glyphs(s, x, y, halign, pen);
        }
    };
};
#endif

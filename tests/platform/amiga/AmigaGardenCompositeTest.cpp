// W1.16: the garden composed into gameplay PF1 matches per-pixel reads of
// the menu caches at the hardware-scrolled garden's source positions.
#include "platform/amiga/AmigaGardenComposite.h"
#include "platform/amiga/AmigaMenuScroll.h"
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {
void require(bool ok, const char* what) {
    if (!ok) { std::fprintf(stderr, "FAILED: %s\n", what); std::exit(1); }
}
bool bit(const std::vector<std::uint8_t>& plane, int bytesPerRow, int x, int y) {
    return (plane[std::size_t(y) * bytesPerRow + (x >> 3)] >> (7 - (x & 7))) & 1;
}
std::uint16_t word(const std::uint8_t* p) { return std::uint16_t(p[0] << 8 | p[1]); }
// The blitter in ascending mode: first/last word masks of 0xffff on A, A
// and B shifted right with the previous word's bits (kept across rows).
void blit(const AmigaGardenBlit& b, const std::uint8_t* lo, const std::uint8_t* hi) {
    using C = AmigaGardenComposite;
    std::uint16_t oldA = 0, oldB = 0;
    const std::uint8_t *a = b.a, *s = b.b;
    std::uint8_t* d = b.d;
    for (unsigned r = 0; r < b.rows; ++r) {
        for (int i = 0; i < C::blitWords; ++i) {
            require(a >= lo && a + 2 <= hi && (!s || (s >= lo && s + 2 <= hi)), "blit reads inside the padded caches");
            const std::uint16_t aw = word(a), bw = s ? word(s) : 0;
            const std::uint16_t as = std::uint16_t(((std::uint32_t(oldA) << 16 | aw) >> b.aShift) & 0xffff);
            const std::uint16_t bs = std::uint16_t(((std::uint32_t(oldB) << 16 | bw) >> b.bShift) & 0xffff);
            oldA = aw; oldB = bw;
            const std::uint16_t old = word(d);
            const std::uint16_t out = std::uint16_t(b.masked ? (as | (old & ~bs)) : s ? (as | bs) : as);
            d[0] = std::uint8_t(out >> 8); d[1] = std::uint8_t(out);
            a += 2; if (s) s += 2; d += 2;
        }
        a += b.aModulo; if (s) s += b.bModulo; d += b.dModulo;
    }
}
}

int main() {
    using C = AmigaGardenComposite;
    std::uint32_t seed = 12345;
    auto next = [&] { seed = seed * 1664525u + 1013904223u; return std::uint8_t(seed >> 24); };
    // One arena so the blits' edge reads (a word before a row, past the
    // last) stay inside it; the pads are random too and must be masked.
    constexpr std::size_t pad = 64, fgBytes = 64 * 384, skyBytes = 64 * 384, entryBytes = 24 * 1152,
        maskBytes = C::wellMaskSize;
    std::vector<std::uint8_t> arena(pad + fgBytes + pad + skyBytes + pad + entryBytes + pad + maskBytes + pad);
    for (auto& b : arena) b = next();
    const std::uint8_t* fgData = arena.data() + pad;
    const std::uint8_t* skyData = fgData + fgBytes + pad;
    const std::uint8_t* entryData = skyData + skyBytes + pad;
    // W1.46: the well's mask from random sprite planes; its padding clear.
    std::uint8_t* maskData = arena.data() + pad + fgBytes + pad + skyBytes + pad + entryBytes + pad;
    {
        std::vector<std::uint8_t> white(16 * 128), black(16 * 128);
        for (auto& b : white) b = next();
        for (auto& b : black) b = next();
        C::buildWellMask(maskData, white.data(), black.data(), 16);
        for (int r = 0; r < C::wellRows; ++r)
            for (int x = 0; x < 8 * C::wellMaskBytes; ++x) {
                const int room = C::wellMaskX + x, c = room - C::wellLeft;
                const bool inside = c >= 0 && c < C::wellWidth;
                const bool want = inside && (((white[r * 16 + c / 8] | black[r * 16 + c / 8]) >> (7 - (c & 7))) & 1);
                require(((maskData[r * C::wellMaskBytes + x / 8] >> (7 - (x & 7))) & 1) == want, "the well mask is the sprite's opacity");
            }
    }
    const std::vector<std::uint8_t> mask(maskData, maskData + maskBytes);
    unsigned maskedViews = 0;
    const std::vector<std::uint8_t> fg(fgData, fgData + fgBytes), sky(skyData, skyData + skyBytes),
        entry(entryData, entryData + entryBytes);
    std::vector<std::uint8_t> q0(48 * 320);
    std::vector<std::uint8_t> p0(48 * 320), p1(48 * 320);
    unsigned views = 0;
    for (int entryMode = 0; entryMode < 2; ++entryMode)
        for (int viewX = -3; viewX <= 352; viewX += entryMode ? 7 : 5)
            for (int viewY = 0; viewY <= 1000; viewY += 37) {
                const auto v = C::view(viewX, viewY, entryMode != 0);
                // The hardware-scrolled garden's source words agree.
                const auto scroll = entryMode ? amigaMenuEntryScrollState(viewX, viewY) : amigaMenuScrollState(viewX, viewY);
                const int fgRowBytes = entryMode ? 24 : 64;
                require(scroll.foregroundOffset == std::uint32_t(v.foregroundRow * fgRowBytes + (v.foregroundX >> 4) * 2) &&
                        (scroll.scrollControl & 15) == 15 - (v.foregroundX & 15), "foreground source matches the scroll");
                require(scroll.backgroundOffset == std::uint32_t(v.skyRow * 64 + (v.skyX >> 4) * 2) &&
                        ((scroll.scrollControl >> 4) & 15) == 15 - (v.skyX & 15), "sky source matches the scroll");
                require(int(scroll.backgroundVisibleLines) == v.skyLines, "the sky cut matches");
                for (auto& b : p0) b = 0xa5;
                for (auto& b : p1) b = 0x5a;
                C::compose(p0.data(), p1.data(), entryMode ? entryData : fgData, skyData, maskData, v);
                const auto& source = entryMode ? entry : fg;
                for (int y = 0; y < C::rows; ++y)
                    for (int x = 32 * C::firstLong; x < 32 * (C::firstLong + C::longCount); ++x) {
                        bool want = false;
                        if (x >= C::apertureX && x < C::apertureX + C::apertureWidth) {
                            const int c = x - C::apertureX;
                            const int roomX = C::worldLeft(v) + c, roomY = C::worldTop(v) + y;
                            const bool well = roomY >= C::wellTop && roomY < C::wellTop + C::wellRows &&
                                roomX >= C::wellMaskX && roomX < C::wellMaskX + 8 * C::wellMaskBytes &&
                                bit(mask, C::wellMaskBytes, roomX - C::wellMaskX, roomY - C::wellTop);
                            want = bit(source, fgRowBytes, v.foregroundX + c, v.foregroundRow + y) ||
                                   (y < v.skyLines && !well && bit(sky, 64, v.skyX + c, v.skyRow + y));
                        }
                        if (bit(p0, 48, x, y) != want) {
                            std::fprintf(stderr, "view %d,%d entry %d: pixel %d,%d\n", viewX, viewY, entryMode, x, y);
                            require(false, "plane zero composes the garden");
                        }
                        require(!bit(p1, 48, x, y), "plane one is cleared");
                    }
                // The blits compose the aperture's pixels; the rest of
                // their words (x 80..271) is PF2's margin; nothing else changes.
                for (auto& b : q0) b = 0xa5;
                AmigaGardenBlit blits[3];
                const unsigned count = C::blits(entryMode ? entryData : fgData, skyData, maskData, q0.data(), v, blits);
                const unsigned spans = v.skyLines > 0 && v.skyLines < C::rows ? 2u : 1u;
                require(count == spans || (count == spans + 1 && blits[spans].masked), "one blit per sky span, then the well's");
                // Every view that shows the well's rows over the sky gets its blit.
                {
                    const int top = C::worldTop(v), left = C::worldLeft(v);
                    const bool meets = top < C::wellTop + C::wellRows && top + (v.skyLines < C::rows ? v.skyLines : C::rows) > C::wellTop &&
                        left < C::wellLeft + C::wellWidth && left + C::apertureWidth > C::wellLeft;
                    require(meets == (count == spans + 1), "the well's blit runs exactly where it meets the sky");
                    if (meets) ++maskedViews;
                }
                for (unsigned i = 0; i < count; ++i) {
                    require(blits[i].aShift < 16 && blits[i].bShift < 16, "shifts fit the blitter");
                    blit(blits[i], arena.data(), arena.data() + arena.size());
                }
                for (int y = 0; y < 320; ++y)
                    for (int x = 0; x < 384; ++x) {
                        if (y < C::rows && x >= C::apertureX && x < C::apertureX + C::apertureWidth) {
                            if (bit(q0, 48, x, y) != bit(p0, 48, x, y)) {
                                std::fprintf(stderr, "blit view %d,%d entry %d: pixel %d,%d\n", viewX, viewY, entryMode, x, y);
                                require(false, "the blits match the composite");
                            }
                        } else if (y < C::rows && x >= 16 * C::blitFirstWord && x < 16 * (C::blitFirstWord + C::blitWords)) {
                            // under the margin
                        } else {
                            require(((q0[std::size_t(y) * 48 + (x >> 3)] >> (7 - (x & 7))) & 1) == ((0xa5 >> (7 - (x & 7))) & 1),
                                    "the blits touch only their words");
                        }
                    }
                // Outside the composed longs the frame is untouched.
                require(p0[0] == 0xa5 && p0[47] == 0xa5 && p1[11] == 0x5a && p0[48 * 284] == 0xa5, "only the aperture longs");
                ++views;
            }
    {   // W1.34: the dither clears exactly the tile's opaque playfield pixels.
        std::vector<std::uint8_t> d0(48 * 284, 0xff), d1(48 * 284, 0xff);
        const std::uint8_t tile[8] = {0x80, 0x41, 0x22, 0x14, 0x08, 0xff, 0x00, 0x3c};
        C::dither(d0.data(), d1.data(), tile);
        for (int y = 0; y < 284; ++y)
            for (int x = 0; x < 384; ++x) {
                const bool set0 = (d0[std::size_t(y) * 48 + (x >> 3)] >> (7 - (x & 7))) & 1;
                const bool set1 = (d1[std::size_t(y) * 48 + (x >> 3)] >> (7 - (x & 7))) & 1;
                require(set0 == set1, "the dither clears both planes alike");
                if (x >= C::apertureX && x < C::apertureX + C::apertureWidth) {
                    const int px = x - C::apertureX;
                    const bool opaque = (tile[y & 7] >> (7 - (px & 7))) & 1;
                    require(set0 == !opaque, "the tile is tiled from the playfield's left");
                } else if (x < 96 || x >= 288) require(set0, "the dither stays in the composite's longs");
            }
    }
    {   // W1.33: the HUD's dither is tiled from GUI x -300 over every byte.
        std::vector<std::uint8_t> pristine(2 * 48 * 284), layer(pristine.size(), 0x33);
        for (std::size_t i = 0; i < pristine.size(); ++i) pristine[i] = std::uint8_t(i * 37u + 11u);
        const std::uint8_t tile[8] = {0x80, 0x41, 0x22, 0x14, 0x08, 0xff, 0x00, 0x3c};
        C::ditherHud(layer.data(), pristine.data(), tile, 2, 284);
        for (int plane = 0; plane < 2; ++plane)
            for (int y = 0; y < 284; ++y)
                for (int x = 0; x < 384; ++x) {
                    const std::size_t at = (std::size_t(plane) * 284 + y) * 48 + (x >> 3);
                    const bool was = (pristine[at] >> (7 - (x & 7))) & 1;
                    const bool set = (layer[at] >> (7 - (x & 7))) & 1;
                    const int gx = x - C::apertureX + 300; // GUI x from the tiling origin
                    const bool opaque = (tile[y & 7] >> (7 - (gx & 7))) & 1;
                    require(set == (was && !opaque), "the HUD dither keeps the pristine HUD under clear pixels");
                }
    }
    require(maskedViews > 20, "views cover the well");
    std::printf("Garden composite: %u views (%u over the well) match the scrolled garden's pixels, by CPU and by blits\n",
                views, maskedViews);
    return 0;
}

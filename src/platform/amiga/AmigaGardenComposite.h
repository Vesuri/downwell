#ifndef DOWNWELL_AMIGA_GARDEN_COMPOSITE_H
#define DOWNWELL_AMIGA_GARDEN_COMPOSITE_H
// W1.16: rmMenu on the gameplay display. The prepared one-bit parallax
// caches (AmigaMenuCache: foreground, sky, the EnterSequence foreground)
// are composed into PF1 at the gameplay aperture, so the HUD (PF2), the
// player and actors (hardware sprites, BOBs) and the effect surface are
// gameplay's own. A composed pixel is white when the foreground is, or
// when the sky is above the sky's cut (objWell's black below y + 64 in
// EnterSequence); plane one is cleared for the BOBs and effects to come.
// The target runs it as blits (blits()); compose() is their portable
// oracle, and the host test checks both against per-pixel cache reads.
// W1.46: objWell has the sky's depth and draws after it, so its opaque
// pixels hide the sky (the moon): a third blit clears the sky under the
// well's silhouette (wellMask) and restores the foreground there.
#include <cstddef>
#include <cstdint>
#include <cstring>

struct AmigaGardenView {
    int foregroundX, foregroundRow; // in the chosen foreground cache
    int skyX, skyRow;
    int skyLines;                   // composed rows that show the sky
    bool entry;                     // the EnterSequence foreground
};

// One blitter pass of the composite: D = A | B, or A alone below the sky's
// cut (b null); masked: D = A | (D & ~B), C reading D, with B the well's
// mask. Only the aperture's pixels are the composite: the rest of
// the blitted words (the shifts' carry, source bits from beyond a row) lie
// under PF2's opaque margins (buildHudPicture), so nothing masks them.
struct AmigaGardenBlit {
    const std::uint8_t *a, *b;
    std::uint8_t* d;
    int aModulo, bModulo, dModulo;
    unsigned aShift, bShift, rows;
    bool masked;
};

struct AmigaGardenComposite {
    // The menu caches' geometry (AmigaMenuScroll.h).
    static constexpr int cacheWidth = 512, cacheHeight = 384, cacheWorldY = 284;
    static constexpr int entryWidth = 192, entryHeight = 1152, entryWorldX = 240;
    // The gameplay PF1 frame (AmigaRenderer.h).
    static constexpr int rowBytes = 48, rows = 284, apertureX = 110, apertureWidth = 160;
    // Longwords 3..8 (x 96..287) cover the aperture; the rest of PF1 stays
    // black, so those longs are written whole with the aperture's mask.
    static constexpr int firstLong = 3, longCount = 6;

    // The blitter's destination: words 5..16 (x 80..271). Word 5 takes the
    // sources' shift carry (up to 15 bits), so x 110 is always source data.
    static constexpr int blitFirstWord = 5, blitWords = 12;
    static constexpr unsigned unionMinterm = 0xfc, aloneMinterm = 0xf0; // A|B, A
    static constexpr unsigned maskedMinterm = 0xf2;                       // A|(C&~B)

    // W1.46: objWell at (272, 512): sprWell (642, 128x128, origin 8,8) from
    // room x 264, y 504. Its black from y + 64 down is the sky's cut
    // (skyLines, the entry's; the garden's sky art ends above it), so the
    // mask holds the silhouette's 72 rows above the cut, at room x
    // wellMaskX.., padded with clear pixels so the 12-word window of any
    // view that shows the well reads inside its row.
    static constexpr int wellLeft = 264, wellTop = 504, wellWidth = 128, wellRows = 72;
    static constexpr int wellMaskX = 48, wellMaskBytes = 68;
    static constexpr unsigned wellMaskSize = unsigned(wellMaskBytes) * wellRows;
    // The mask from the sprite's white and black planes (opaque = either),
    // `rowBytes` bytes a sprite row. The rest of `mask` is left clear.
    static void buildWellMask(std::uint8_t* mask, const std::uint8_t* white, const std::uint8_t* black, int rowBytes) {
        std::memset(mask, 0, wellMaskSize);
        for (int r = 0; r < wellRows; ++r)
            for (int i = 0; i < wellWidth / 8; ++i)
                mask[r * wellMaskBytes + (wellLeft - wellMaskX) / 8 + i] =
                    std::uint8_t(white[r * rowBytes + i] | black[r * rowBytes + i]);
    }
    // The view's room left/top (the chosen foreground cache's origin).
    static int worldLeft(const AmigaGardenView& v) { return v.entry ? v.foregroundX + entryWorldX : v.foregroundX; }
    static int worldTop(const AmigaGardenView& v) { return v.entry ? v.foregroundRow : v.foregroundRow + cacheWorldY; }

    static int clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

    // The view's left/top in room pixels (camMain's view x - 80, y - 142),
    // with the clamps of the hardware-scrolled garden (AmigaMenuScroll.cpp).
    static AmigaGardenView view(int viewX, int viewY, bool entry) {
        AmigaGardenView v{};
        const int maximumX = cacheWidth - 176;
        v.skyX = clamp(viewX / 6, 0, maximumX);
        v.skyRow = clamp(viewY / 11, 0, cacheHeight - rows);
        v.entry = entry;
        if (entry) {
            v.foregroundX = clamp(viewX - entryWorldX, 0, entryWidth - 176);
            v.foregroundRow = clamp(viewY, 0, entryHeight - rows);
            v.skyLines = clamp(576 - viewY, 0, rows);
        } else {
            v.foregroundX = clamp(viewX, 0, maximumX);
            v.foregroundRow = clamp(viewY, cacheWorldY, cacheWorldY + cacheHeight - rows) - cacheWorldY;
            v.skyLines = rows;
        }
        return v;
    }

    static std::uint32_t load(const std::uint8_t* p) {
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
        std::uint32_t v; std::memcpy(&v, p, 4); return v;
#else
        return std::uint32_t(p[0]) << 24 | std::uint32_t(p[1]) << 16 | std::uint32_t(p[2]) << 8 | p[3];
#endif
    }
    static void store(std::uint8_t* p, std::uint32_t v) {
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
        std::memcpy(p, &v, 4);
#else
        p[0] = std::uint8_t(v >> 24); p[1] = std::uint8_t(v >> 16); p[2] = std::uint8_t(v >> 8); p[3] = std::uint8_t(v);
#endif
    }
    // 32 source pixels from bit offset `bit` of a row of `longs` longwords
    // (two aligned reads); bits outside the row read as zero.
    static std::uint32_t pixels(const std::uint8_t* row, int longs, int bit) {
        if (bit <= -32 || bit >= longs * 32) return 0;
        if (bit < 0) return pixels(row, longs, 0) >> -bit;
        const int w = bit >> 5, s = bit & 31;
        std::uint32_t v = load(row + 4 * w);
        if (s) { v <<= s; if (w + 1 < longs) v |= load(row + 4 * w + 4) >> (32 - s); }
        return v;
    }

    static std::uint32_t apertureMask(int index) {
        const int left = 32 * (firstLong + index);
        std::uint32_t m = 0;
        for (int j = 0; j < 32; ++j)
            if (left + j >= apertureX && left + j < apertureX + apertureWidth) m |= 0x80000000u >> j;
        return m;
    }

    // A source's first word (bytes from its row start) and right shift, so
    // that destination x reads source bit `first + x - apertureX`.
    static void source(int first, int& byteOffset, unsigned& shift) {
        const int t = first + 16 * blitFirstWord - apertureX; // source bit of the first destination bit
        const int word = t >= 0 ? (t + 15) / 16 : -((-t) / 16);
        byteOffset = 2 * word;
        shift = unsigned(16 * word - t);
    }
    // The composite as one or two blits (two when the sky's cut splits the
    // rows), then the well's masked blit where its silhouette meets the
    // sky. plane0 is the frame's first plane; returns the blit count.
    static unsigned blits(const std::uint8_t* foreground, const std::uint8_t* sky, const std::uint8_t* wellMask,
                          std::uint8_t* plane0, const AmigaGardenView& v, AmigaGardenBlit (&out)[3]) {
        const int fgBytes = (v.entry ? entryWidth : cacheWidth) / 8, skyBytes = cacheWidth / 8;
        int fgOffset, skyOffset;
        unsigned fgShift, skyShift;
        source(v.foregroundX, fgOffset, fgShift);
        source(v.skyX, skyOffset, skyShift);
        const std::uint8_t* a = foreground + v.foregroundRow * fgBytes + fgOffset;
        const std::uint8_t* b = sky + v.skyRow * skyBytes + skyOffset;
        std::uint8_t* d = plane0 + 2 * blitFirstWord;
        const int skyRows = clamp(v.skyLines, 0, rows);
        unsigned count = 0;
        if (skyRows)
            out[count++] = {a, b, d, fgBytes - 2 * blitWords, skyBytes - 2 * blitWords,
                            rowBytes - 2 * blitWords, fgShift, skyShift, unsigned(skyRows), false};
        if (skyRows < rows)
            out[count++] = {a + skyRows * fgBytes, nullptr, d + skyRows * rowBytes, fgBytes - 2 * blitWords, 0,
                            rowBytes - 2 * blitWords, fgShift, 0, unsigned(rows - skyRows), false};
        int first, end, maskOffset;
        unsigned maskShift;
        if (wellMask && wellSpan(v, first, end, maskOffset, maskShift))
            out[count++] = {a + first * fgBytes, wellMask + (worldTop(v) + first - wellTop) * wellMaskBytes + maskOffset,
                            d + first * rowBytes, fgBytes - 2 * blitWords, wellMaskBytes - 2 * blitWords,
                            rowBytes - 2 * blitWords, fgShift, maskShift, unsigned(end - first), true};
        return count;
    }
    // The composed rows [first, end) where the well's silhouette meets the
    // sky, and the mask's source word and shift; false when none.
    static bool wellSpan(const AmigaGardenView& v, int& first, int& end, int& maskOffset, unsigned& maskShift) {
        const int top = worldTop(v), left = worldLeft(v);
        first = clamp(wellTop - top, 0, rows);
        end = clamp(wellTop + wellRows - top, 0, clamp(v.skyLines, 0, rows));
        if (first >= end || left + apertureWidth <= wellLeft || left >= wellLeft + wellWidth) return false;
        source(left - wellMaskX, maskOffset, maskShift);
        return maskOffset >= 0 && maskOffset + 2 * blitWords <= wellMaskBytes;
    }

    // plane0/plane1: the PF1 frame's two planes (rowBytes per row, row 0 at
    // the view's top). foreground is the cache `view.entry` selects.
    static void compose(std::uint8_t* plane0, std::uint8_t* plane1,
                        const std::uint8_t* foreground, const std::uint8_t* sky,
                        const std::uint8_t* wellMask, const AmigaGardenView& v) {
        std::uint32_t masks[longCount];
        for (int i = 0; i < longCount; ++i) masks[i] = apertureMask(i);
        const int fgLongs = (v.entry ? entryWidth : cacheWidth) / 32, skyLongs = cacheWidth / 32;
        const int top = worldTop(v), maskX = worldLeft(v) - wellMaskX;
        for (int r = 0; r < rows; ++r) {
            const int maskRow = top + r - wellTop;
            const std::uint8_t* well = wellMask && maskRow >= 0 && maskRow < wellRows ? wellMask + maskRow * wellMaskBytes : nullptr;
            const std::uint8_t* fg = foreground + (v.foregroundRow + r) * fgLongs * 4;
            const std::uint8_t* sk = sky + (v.skyRow + r) * skyLongs * 4;
            std::uint8_t* d0 = plane0 + r * rowBytes + firstLong * 4;
            std::uint8_t* d1 = plane1 + r * rowBytes + firstLong * 4;
            for (int i = 0; i < longCount; ++i) {
                const int x = 32 * (firstLong + i) - apertureX; // aperture column of bit 0
                std::uint32_t out = pixels(fg, fgLongs, v.foregroundX + x);
                if (r < v.skyLines)
                    out |= pixels(sk, skyLongs, v.skyX + x) & ~(well ? pixels(well, wellMaskBytes / 4, maskX + x) : 0u);
                store(d0 + 4 * i, out & masks[i]);
                store(d1 + 4 * i, 0);
            }
        }
    }
    // W1.34: ditherFade draws sprDitherFade's 8x8 tile, tiled from the
    // playfield's top left (surfaceDissipate), in opaque black over the
    // playfield. tile[y] holds a row's opaque pixels, bit 7 leftmost. The
    // composed frame's pen 0 is black, so both planes clear under the tile.
    // W1.38: it runs on every garden frame while the tile shows, so it
    // clears the composite's own longwords 3..8 (x 96..287; their bits
    // outside the aperture lie under PF2's opaque margins) a long at a time,
    // and skips the tile's empty rows. The tile repeats every eight pixels,
    // so one byte replicated is the whole row's mask in any byte order.
    static void dither(std::uint8_t* plane0, std::uint8_t* plane1, const std::uint8_t tile[8]) {
        // Frame byte b's leftmost pixel is playfield x 8b - 110, so the
        // tile's bit (8b - 110) mod 8 = 2 comes first: rotate left by 2.
        constexpr unsigned phase = unsigned(-apertureX) & 7u;
        for (int y = 0; y < rows; ++y) {
            const std::uint32_t clear = rowMask(tile[y & 7], phase);
            if (!clear) continue;
            clearLongs(plane0 + y * rowBytes + 4 * firstLong, clear, longCount);
            clearLongs(plane1 + y * rowBytes + 4 * firstLong, clear, longCount);
        }
    }
    // W1.33: splash stage 6 tiles sprDitherFade from GUI x -300 over the
    // whole HUD (objControlerN's Draw GUI). The HUD layer's byte b starts at
    // GUI x 8b - 110, so the tile's bit (8b + 190) mod 8 = 6 comes first.
    // layer = pristine with the tile's opaque pixels cleared, in every plane.
    // W1.37: a long at a time, and both planes of a row before the next row,
    // so a pass begun at the top of the field stays ahead of the beam.
    static void ditherHud(std::uint8_t* layer, const std::uint8_t* pristine, const std::uint8_t tile[8],
                          int planes, int layerRows) {
        constexpr unsigned phase = unsigned(300 - apertureX) & 7u;
        static_assert(rowBytes % 4 == 0, "whole longwords per row");
        for (int y = 0; y < layerRows; ++y) {
            const std::uint32_t keep = ~rowMask(tile[y & 7], phase);
            for (int plane = 0; plane < planes; ++plane) {
                const std::size_t row = (std::size_t(plane) * layerRows + y) * rowBytes;
                const Long* from = reinterpret_cast<const Long*>(pristine + row);
                Long* to = reinterpret_cast<Long*>(layer + row);
                for (int x = 0; x < rowBytes / 4; ++x) to[x] = from[x] & keep;
            }
        }
    }
private:
    // A long at an even address, read directly (the masks are a byte
    // repeated, so any byte order; memcpy is a byte-loop call on the target).
    typedef std::uint32_t __attribute__((may_alias, aligned(2))) Long;
    // The tile row's opaque pixels, rotated left by phase, in all four bytes.
    static std::uint32_t rowMask(unsigned tileRow, unsigned phase) {
        const unsigned m = ((tileRow << phase) | (tileRow >> (8 - phase))) & 0xffu;
        return std::uint32_t(m) * 0x01010101u;
    }
    static void clearLongs(std::uint8_t* p, std::uint32_t clear, int count) {
        Long* l = reinterpret_cast<Long*>(p);
        for (int i = 0; i < count; ++i) l[i] &= ~clear;
    }
};

#endif

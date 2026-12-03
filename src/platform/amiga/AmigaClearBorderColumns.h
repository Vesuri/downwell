#ifndef DOWNWELL_AMIGA_CLEAR_BORDER_COLUMNS_H
#define DOWNWELL_AMIGA_CLEAR_BORDER_COLUMNS_H
#include "AmigaSelectionBorderPrepared.h"
#include "AmigaRenderer.h"
#include "core/LevelClearPresentation.h"
#include "framework/AmigaHardware.h"

// W1.44: the upgrade scene shows gameplay's HUD on PF2 and its selection
// layer on PF1, so Result's wall columns become hardware sprites 4-7 under
// PF1 (and the player's channels 0-3). Only the well's x 0-32 and 128-160 can
// show wall: the border loops' tiles reach x 24 and 136 at most. One planar
// canvas of those columns holds the loops in world space, rebuilt when the
// area or seam row changes; each frame blits its visible rows into the back
// pair of four 16-pixel sprite columns. All of it is Chip RAM.
class AmigaClearBorderColumns {
public:
    static constexpr unsigned stride = AmigaSelectionBorderPrepared::columnsWidth / 8;
    static constexpr unsigned height = AmigaSelectionLayer::height, planeBytes = stride * height;
    static constexpr unsigned cacheBytes = planeBytes * 2;
    static constexpr unsigned channels = 4, lines = 284, channelBytes = (lines + 2) * 4;
    static constexpr unsigned spriteBytes = channels * channelBytes;
    static constexpr unsigned bytes = cacheBytes + 2 * spriteBytes;
    // Well x of each sprite column; canvas words 0-3 hold x 0, 16, 128, 144.
    static constexpr int columnX[channels] = {0, 16, 128, 144};

    void invalidate() { ready_ = false; }
    bool bind(UBYTE* storage) {
        if (!storage || (reinterpret_cast<unsigned long>(storage) & 7)) return false;
        if (storage_ != storage) { storage_ = storage; ready_ = false; }
        return true;
    }
    // Rebuild the canvas for a new area or seam row. The caller drains the
    // blitter first if sprites composed from the old canvas are still shown;
    // they are copies, so the canvas itself is never DMA-visible.
    bool render(const UBYTE* pack, const UBYTE* end, const downwell::LevelClearPresentation::Frame& frame) {
        if (!storage_ || frame.borderRow < 0 || frame.borderRow > 36) return false;
        if (ready_ && pack_ == pack && end_ == end && area_ == frame.area && row_ == frame.borderRow) return true;
        if (!AmigaSelectionBorderPrepared::render(storage_, pack, end, frame.area, frame.borderRow, true)) {
            ready_ = false;
            return false;
        }
        pack_ = pack; end_ = end; area_ = frame.area; row_ = frame.borderRow; ready_ = true;
        return true;
    }
    // Pixel art in the replacement bank is identical (see AmigaClearBank).
    void rebindEquivalentArtwork(const UBYTE* pack, const UBYTE* end) {
        if (ready_) { pack_ = pack; end_ = end; }
    }
    const UBYTE* canvas(unsigned top) const {
        return ready_ && top <= height - lines ? storage_ + top * stride : nullptr;
    }
    UWORD* sprite(unsigned back, unsigned channel) const {
        return reinterpret_cast<UWORD*>(storage_ + cacheBytes + back * spriteBytes + channel * channelBytes);
    }
    // Blit rows top..top+283 of the canvas into the back sprites: one word
    // per plane and line, interleaved as SPRxDATA/SPRxDATB.
    bool compose(unsigned back, unsigned top) {
        const UBYTE* rows = canvas(top);
        if (back >= 2 || !rows) return false;
        for (unsigned channel = 0; channel < channels; ++channel) {
            UWORD* data = sprite(back, channel);
            control(data, unsigned(downwellDisplayHStart + downwellPlayfieldX + columnX[channel]));
            data[2 + 2 * lines] = data[3 + 2 * lines] = 0;
            for (unsigned plane = 0; plane < 2; ++plane)
                AmigaHardware::blitterGeneral({
                    reinterpret_cast<const UWORD*>(rows + plane * planeBytes + channel * 2), nullptr, nullptr,
                    data + 2 + plane, WORD(stride - 2), 0, 0, 2,
                    0x09f0, 0, 0xffff, 0xffff, UWORD(lines << 6 | 1)});
        }
        return true;
    }
    // SPRxPOS/SPRxCTL as Sprite::setX/setY write them: lines rows from the
    // display's first line at hardware position x.
    static void control(UWORD* data, unsigned x) {
        const unsigned y = downwellDisplayVStart, stop = y + lines;
        data[0] = UWORD((y & 0xff) << 8 | (x >> 1 & 0xff));
        data[1] = UWORD((stop & 0xff) << 8 | (y > 255 ? 4 : 0) | (stop > 255 ? 2 : 0) | (x & 1));
    }
    // CPU form of compose(), for verification.
    static void reference(const UBYTE* rows, UWORD* out, unsigned channel) {
        for (unsigned y = 0; y < lines; ++y)
            for (unsigned plane = 0; plane < 2; ++plane) {
                const UBYTE* p = rows + plane * planeBytes + y * stride + channel * 2;
                out[2 * y + plane] = UWORD(p[0] << 8 | p[1]);
            }
    }
private:
    UBYTE* storage_ = nullptr;
    const UBYTE* pack_ = nullptr;
    const UBYTE* end_ = nullptr;
    int area_ = 0, row_ = -1;
    bool ready_ = false;
};
#endif

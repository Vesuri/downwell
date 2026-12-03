#include "AmigaSelectionLayer.h"
#include "core/DwapPack.h"
#include "framework/Bitmap.h"
#include "core/NarrowArithmetic.h"

namespace {
using downwell::DwapPack;
using downwell::readBE16;
using downwell::readBE32;
}

bool AmigaSelectionLayer::render(UBYTE* target, const UBYTE* pack, const UBYTE* end,
    const Command* commands, unsigned count, unsigned& paintedPixels) {
    paintedPixels = 0;
    if (!target || count > capacity || (count && !commands)) return false;
    // Banks are immutable between explicit invalidations. Camera-only frames
    // must not repeat asset-directory lookups or reconstruct Bitmap wrappers.
    if (initialized_ && target_ == target && pack_ == pack && end_ == end && count_ == count) {
        unsigned i = 0;
        while (i < count && previous_[i] == commands[i]) ++i;
        if (i == count) return true;
    }
    const UBYTE* records[capacity];
    const bool boundBank = bindingsValid_ && initialized_ && target_ == target &&
        pack_ == pack && end_ == end;
    for (unsigned i = 0; i < count; ++i) {
        const auto& c = commands[i];
        if (c.id > 65535 || c.frame > 65535 || c.pen < -1 || c.pen > 3) return false;
        bool bound = boundBank && i < count_ && previous_[i].id == c.id && previous_[i].frame == c.frame;
        const auto* r = records[i] = bound ? records_[i] : DwapPack::find(pack, end, c.id, c.frame);
        // Format 3 is two colour planes and a mask; format 1 (W1.48's flash
        // slot) is the mask alone, drawn only in a pen.
        const unsigned format = r ? readBE16(r+14) : 0;
        if (!r || (format != 3 && (format != 1 || c.pen < 0))) return false;
        const unsigned w = readBE16(r+8), h = readBE16(r+10), dma = readBE16(r+12);
        const unsigned offset = readBE32(r+16), length = readBE32(r+20);
        if (!w || !h || dma < w || (dma & 15) || offset > unsigned(end-pack) ||
            length > unsigned(end-pack)-offset || length != (dma/8)*h*format || length/format > 65535) return false;
        auto& b = next_[i];
        b = {c.x - static_cast<short>(readBE16(r+4)), c.y - static_cast<short>(readBE16(r+6)), int(w), int(h)};
        const int right = b.x+b.width < int(width) ? b.x+b.width : int(width);
        const int bottom = b.y+b.height < int(height) ? b.y+b.height : int(height);
        if (b.x < 0) b.x = 0;
        if (b.y < 0) b.y = 0;
        b.width = right > b.x ? right-b.x : 0;
        b.height = bottom > b.y ? bottom-b.y : 0;
    }
    unsigned dirtyCount = 0;
    const auto add = [&](Rect r) {
        if (!r.width || !r.height) return;
        for (unsigned i = 0; i < dirtyCount;) {
            if (!r.overlaps(dirty_[i])) { ++i; continue; }
            const auto old = dirty_[i];
            const int right = r.x+r.width > old.x+old.width ? r.x+r.width : old.x+old.width;
            const int bottom = r.y+r.height > old.y+old.height ? r.y+r.height : old.y+old.height;
            if (old.x < r.x) r.x = old.x;
            if (old.y < r.y) r.y = old.y;
            r.width = right-r.x; r.height = bottom-r.y;
            dirty_[i] = dirty_[--dirtyCount]; i = 0;
        }
        dirty_[dirtyCount++] = r;
    };
    Bitmap destination(target, width, height, 2, false, false, dmaWidth);
    const bool fresh = !initialized_ || target_ != target || pack_ != pack || end_ != end;
    if (fresh) {
        destination.clear(0, 0, dmaWidth, height);
        add({0, 0, int(width), int(height)});
    } else for (unsigned i = 0; i < count_ || i < count; ++i) {
        if (i < count_ && i < count && previous_[i] == commands[i]) continue;
        if (i < count_) add(bounds_[i]);
        if (i < count) add(next_[i]);
    }
    for (unsigned i = 0; i < dirtyCount; ++i) {
        const auto& d = dirty_[i];
        // Bitmap::clear is word-aligned; partial damage needs its masked
        // rectangle helper so adjacent retained pixels are not erased.
        if (!fresh) destination.solidRect(d.x, d.y, d.width, d.height, 0);
        paintedPixels += downwell::mulu16(d.width, d.height); // clipped to the 160x608 layer
        for (unsigned j = 0; j < count; ++j) {
            // Both masked operations replace, rather than blend, every set
            // mask bit. An immediately following identical mask/position
            // overwrites this pass completely, including a different pen.
            // Keep the original commands/bounds for validation and damage.
            if (j + 1 < count) {
                const auto& a = commands[j]; const auto& b = commands[j+1];
                if (a.id == b.id && a.frame == b.frame && a.x == b.x && a.y == b.y) continue;
            }
            const auto& b = next_[j];
            if (!d.overlaps(b)) continue;
            const auto& c = commands[j]; const auto* r = records[j];
            const int x = d.x > b.x ? d.x : b.x, y = d.y > b.y ? d.y : b.y;
            const int right = d.x+d.width < b.x+b.width ? d.x+d.width : b.x+b.width;
            const int bottom = d.y+d.height < b.y+b.height ? d.y+d.height : b.y+b.height;
            const int sx = x - (c.x - static_cast<short>(readBE16(r+4)));
            const int sy = y - (c.y - static_cast<short>(readBE16(r+6)));
            Bitmap source(const_cast<UBYTE*>(pack+readBE32(r+16)), readBE16(r+8), readBE16(r+10), 2, false, false, readBE16(r+12));
            Bitmap mask(static_cast<UBYTE*>(source.data)+(readBE16(r+14)==1?0:source.bitplaneSizeInBytes*2),
                        source.width, source.height, 1, false, false, source.dataWidth);
            if (c.pen < 0) destination.copyWithMask(source, mask, x,y,sx,sy,sx,sy,right-x,bottom-y);
            else for (unsigned plane = 0; plane < 2; ++plane) {
                Bitmap output(target+plane*planeBytes, width, height, 1, false, false, dmaWidth);
                output.patternWithMask(mask, x,y,sx,sy,right-x,bottom-y,(c.pen & (1u<<plane)) ? 0xffff : 0);
            }
        }
    }
    for (unsigned i = 0; i < count; ++i) {
        previous_[i] = commands[i]; bounds_[i] = next_[i]; records_[i] = records[i];
    }
    count_ = count; target_ = target; pack_ = pack; end_ = end; initialized_ = true;
    bindingsValid_ = true;
    return true;
}

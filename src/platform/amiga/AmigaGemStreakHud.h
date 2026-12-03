#ifndef DOWNWELL_AMIGA_GEM_STREAK_HUD_H
#define DOWNWELL_AMIGA_GEM_STREAK_HUD_H
#include "AmigaHudMaskedOwner.h"
#include "core/CompactHud.h"

// scrDrawHud4x3Top's gem streak block on the fixed HUD layer: the streak
// bar (sprGemBar 393 columns as fills, caps as art), " N" in scrGemmyText
// layers with sprGemS 133 centred on its width, or at the threshold the
// gem-high bar, sprGemBarSr/Sl 394/395 and sprGemhighMotion 397 (gem-sick
// 400 with pugLessResist). One staged region is composed in ordinary memory
// and published in one masked pass that also erases exactly the pixels the
// previous publish set: the block may overlap other HUD writers' regions
// (the bar reaches x 82..300 at the 480-update gem-sick timer), so it never
// clears a rectangle. W3.26: the block is cropped to the well (x 110..269,
// as the original shows a full-width gem-high bar), so it never covers the
// border or the margins and its erase leaves them intact.
struct AmigaGemStreakHud {
    struct View {
        bool visible = false, high = false, sick = false;
        unsigned streak = 0;
        long line = 0; // gemLine, Q16
        int cap = 0, motion = 0, drawY = 0;
        bool operator==(const View& o) const {
            if (visible != o.visible) return false;
            if (!visible) return true;
            return high == o.high && sick == o.sick && line == o.line && drawY == o.drawY &&
                (high ? cap == o.cap && motion == o.motion : streak == o.streak);
        }
        bool operator!=(const View& o) const { return !(*this == o); }
        // The composed block is drawn relative to drawY.
        bool sameContent(const View& o) const {
            return visible && o.visible && high == o.high && sick == o.sick && line == o.line &&
                (high ? cap == o.cap && motion == o.motion : streak == o.streak);
        }
    };
    // view x + 81 on the logical display. The gem-high line reaches
    // round(58 * 480 / 300) = 93: caps span x 82..300, so the stage spans
    // x 80..303; rows y - 4 .. y + 17 (digits at y + 7, 10 rows).
    enum { drawX = downwellPlayfieldX + 81, stageX = 80, words = 14, rowsAbove = 4, rows = 22 };

    static View view(const downwell::CompactGemStreakHud& hud, bool drawn, unsigned streak,
                     bool sick, int drawY) {
        View v;
        if (!drawn || !hud.show) return v;
        v.visible = true; v.high = hud.high(streak); v.sick = sick; v.streak = streak;
        v.line = hud.gemLine; v.cap = hud.capFrame(); v.motion = hud.frameHigh(); v.drawY = drawY;
        return v;
    }
    bool bind(const UBYTE* game, const UBYTE* gameEnd) {
        if (game == game_) return valid_;
        game_ = game; valid_ = false; composed_ = false; owner_.invalidate(); shown_ = View();
        for (unsigned d = 0; d < 10; ++d)
            if (!amigaRendererPrepareHudArt(&digits_[d], game, gameEnd, UWORD(65100 + d), 0)) return false;
        for (unsigned f = 0; f < 3; ++f)
            if (!amigaRendererPrepareHudArt(&right_[f], game, gameEnd, 394, UWORD(f)) ||
                !amigaRendererPrepareHudArt(&left_[f], game, gameEnd, 395, UWORD(f))) return false;
        for (unsigned f = 0; f < 14; ++f)
            if (!amigaRendererPrepareHudArt(&high_[f], game, gameEnd, 397, UWORD(f)) ||
                !amigaRendererPrepareHudArt(&sick_[f], game, gameEnd, 400, UWORD(f))) return false;
        return valid_ = amigaRendererPrepareHudArt(&icon_, game, gameEnd, 133, 0) &&
            amigaRendererPrepareHudArt(&capRight_, game, gameEnd, 393, 0) &&
            amigaRendererPrepareHudArt(&capLeft_, game, gameEnd, 393, 2);
    }
    void release() { game_ = nullptr; valid_ = false; composed_ = false; owner_.invalidate(); shown_ = View(); }
    // The HUD layer was repainted by another writer: forget what is shown.
    void invalidate() { owner_.invalidate(); shown_ = View(); }
    // Publish v, erasing what the previous publish set and v does not.
    bool draw(AmigaRenderer* renderer, const View& v) {
        if (!valid_ || !renderer || !renderer->hud) return false;
        if (!v.visible) { owner_.hide(renderer); shown_ = View(); return true; }
        if (redrawChanged(renderer, v)) { shown_ = v; return true; }
        shown_ = View();
        if (!stage(v)) return false;
        owner_.publish(renderer);
        shown_ = v;
        return true;
    }
    // Content only, for a writer that has just repainted the region.
    bool compose(AmigaRenderer* renderer, const View& v) {
        shown_ = View();
        if (!valid_ || !renderer || !renderer->hud) return false;
        if (!v.visible) { owner_.invalidate(); return true; }
        if (!stage(v)) return false;
        owner_.publish(renderer, true);
        shown_ = v;
        return true;
    }

private:
    // A block that only moved (the camera scrolled) keeps its composed stage.
    bool stage(const View& v) {
        if (composed_ && v.sameContent(content_) && owner_.move(v.drawY - rowsAbove)) return true;
        composed_ = owner_.begin(stageX, v.drawY - rowsAbove, words, rows) && compose(v);
        if (composed_) crop();
        content_ = v;
        return composed_;
    }
    enum { wellLeft = downwellPlayfieldX, wellRight = downwellPlayfieldX + downwellPlayfieldWidth };
    void crop() { crop(0, owner_.stage()->words - 1, 0, owner_.stage()->rows); }
    void crop(unsigned firstWord, unsigned lastWord, unsigned firstRow, unsigned endRow) {
        AmigaHudStage& s = *owner_.stage();
        for (unsigned w = firstWord; w <= lastWord; ++w) {
            const int left = wellLeft - (s.x + 16 * int(w)), right = wellRight - (s.x + 16 * int(w));
            if (left <= 0 && right >= 16) continue;
            const UWORD keep = left >= 16 || right <= 0 ? 0 :
                UWORD((0xffffu >> (left > 0 ? left : 0)) & (0xffffu << (16 - (right < 16 ? right : 16))));
            for (unsigned r = firstRow; r < endRow; ++r) {
                s.low[r][w] &= keep; s.high[r][w] &= keep; s.mask[r][w] &= keep;
            }
        }
    }
    bool fill(int x0, int x1, int y, unsigned pen) {
        return amigaHudStageFill(owner_.stage(), x0, y, x1 - x0 + 1, 1, pen) != 0;
    }
    // Gem high animates its caps (time % 3) and motion frame every update,
    // and the bar ends move a pixel every few updates as the timer runs
    // down. While the block stays high and its stage still holds the shown
    // view, only the stage words under the changed pieces (old and new) and
    // the moved bar ends are recomposed, in source order clipped to each
    // box. At the same row only those words are published, with the erase
    // of what the previous publish set there (the rest of the shown block
    // is already right); a block that moved (GemStreakRise) publishes the
    // whole updated stage at its new row.
    struct Box { int firstWord, lastWord, firstRow, endRow; };
    enum { boxCapacity = 10 };
    Box boxes_[boxCapacity];
    unsigned boxCount_ = 0;
    const AmigaHudArt& motionArt(const View& v) const { return v.sick ? sick_[v.motion] : high_[v.motion]; }
    void addBox(int left, int right, int top, int bottom) { // stage pixels, inclusive x, half-open y
        if (boxCount_ < boxCapacity) boxes_[boxCount_++] = {left >> 4, right >> 4, top, bottom};
        else boxCount_ = boxCapacity + 1;
    }
    void addArt(const AmigaHudArt& art, int anchorX, int anchorY, int y) {
        const int left = anchorX + art.left - stageX, top = anchorY + art.top - (y - rowsAbove);
        addBox(left, left + int(art.width) - 1, top, top + int(art.height));
    }
    void addPiece(const AmigaHudArt& before, int beforeX, const AmigaHudArt& after, int afterX, int anchorY, int y) {
        if (&before == &after && beforeX == afterX) return;
        addArt(before, beforeX, anchorY, y);
        addArt(after, afterX, anchorY, y);
    }
    bool redrawChanged(AmigaRenderer* renderer, const View& v) {
        const View& o = shown_;
        if (!o.visible || !o.high || !v.high || !composed_ || !owner_.composed() ||
            !content_.sameContent(o) || !owner_.shownAt(stageX, o.drawY - rowsAbove, words, rows)) return false;
        const bool moved = o.drawY != v.drawY;
        const int x = drawX, y = v.drawY;
        const int oldColumns = int(o.line >> 16), columns = int(v.line >> 16);
        const int oldRight = x + downwell::CompactGemStreakHud::anchor(o.line);
        const int oldLeft = x + downwell::CompactGemStreakHud::anchor(-o.line);
        const int right = x + downwell::CompactGemStreakHud::anchor(v.line);
        const int left = x + downwell::CompactGemStreakHud::anchor(-v.line);
        boxCount_ = 0;
        if (oldColumns != columns) {
            const int bar0 = x - oldColumns - 2, bar1 = x - columns - 2;   // left ends
            const int end0 = x + oldColumns + 1, end1 = x + columns + 1;   // right ends
            addBox((bar0 < bar1 ? bar0 : bar1) - stageX, (bar0 < bar1 ? bar1 : bar0) - stageX, rowsAbove + 1, rowsAbove + 9);
            addBox((end0 < end1 ? end0 : end1) - stageX, (end0 < end1 ? end1 : end0) - stageX, rowsAbove + 1, rowsAbove + 9);
        }
        addPiece(right_[o.cap], oldRight, right_[v.cap], right, y, y);
        addPiece(left_[o.cap], oldLeft, left_[v.cap], left, y, y);
        addPiece(motionArt(o), x, motionArt(v), x, y + 5, y);
        if (boxCount_ > boxCapacity) return false;
        // Merge overlapping or touching boxes, so no word is published twice.
        for (bool merged = true; merged;) {
            merged = false;
            for (unsigned i = 0; i < boxCount_ && !merged; ++i)
                for (unsigned j = i + 1; j < boxCount_; ++j) {
                    Box& a = boxes_[i];
                    const Box& b = boxes_[j];
                    if (a.firstWord > b.lastWord + 1 || b.firstWord > a.lastWord + 1 ||
                        a.firstRow > b.endRow || b.firstRow > a.endRow) continue;
                    if (b.firstWord < a.firstWord) a.firstWord = b.firstWord;
                    if (b.lastWord > a.lastWord) a.lastWord = b.lastWord;
                    if (b.firstRow < a.firstRow) a.firstRow = b.firstRow;
                    if (b.endRow > a.endRow) a.endRow = b.endRow;
                    boxes_[j] = boxes_[--boxCount_];
                    merged = true;
                    break;
                }
        }
        for (unsigned i = 0; i < boxCount_; ++i) {
            const Box& b = boxes_[i];
            if (b.firstWord < 0 || b.lastWord >= int(words) || b.firstRow < 0 || b.endRow > int(rows) ||
                b.firstWord > b.lastWord || b.firstRow >= b.endRow) return false;
        }
        AmigaHudStage& s = *owner_.stage();
        s.x = stageX; s.y = y - rowsAbove;
        composed_ = false;
        if (!moved) amigaRendererClearClipRect(renderer);
        static const unsigned char pens[8] = {3, 2, 1, 1, 1, 1, 2, 3};
        const int x0 = x - columns - 2, x1 = x + columns + 1;
        const auto& motion = motionArt(v);
        for (unsigned i = 0; i < boxCount_; ++i) {
            const Box& b = boxes_[i];
            const unsigned w0 = unsigned(b.firstWord), w1 = unsigned(b.lastWord), r0 = unsigned(b.firstRow),
                r1 = unsigned(b.endRow);
            // The bar (stage rows rowsAbove+1 .. +8, pixels x0..x1) written
            // straight into the box's words; every other word starts empty.
            const int bar0 = x0 - stageX, bar1 = x1 - stageX;
            for (unsigned r = r0; r < r1; ++r) {
                const int barRow = int(r) - (rowsAbove + 1);
                const bool inBar = barRow >= 0 && barRow < 8;
                const UWORD low = inBar && (pens[inBar ? barRow : 0] & 1) ? 0xffff : 0;
                const UWORD high = inBar && (pens[inBar ? barRow : 0] & 2) ? 0xffff : 0;
                for (unsigned w = w0; w <= w1; ++w) {
                    UWORD mask = 0;
                    if (inBar) {
                        const int first = 16 * int(w), last = first + 15;
                        if (bar0 <= last && bar1 >= first) {
                            mask = 0xffff;
                            if (bar0 > first) mask &= UWORD(0xffffu >> (bar0 - first));
                            if (bar1 < last) mask &= UWORD(0xffffu << (last - bar1));
                        }
                    }
                    s.mask[r][w] = mask; s.low[r][w] = low; s.high[r][w] = high;
                }
            }
            if (!amigaHudStagePlaceBox(&s, &right_[v.cap], right, y, -1, w0, w1, r0, r1) ||
                !amigaHudStagePlaceBox(&s, &left_[v.cap], left, y, -1, w0, w1, r0, r1) ||
                !amigaHudStagePlaceBox(&s, &motion, x, y + 5, -1, w0, w1, r0, r1)) return false;
            crop(w0, w1, r0, r1);
            if (!moved) owner_.publishBox(renderer, w0, w1, r0, r1);
        }
        if (moved && !owner_.move(s.y)) return false;
        if (moved) owner_.publish(renderer);
        composed_ = true;
        content_ = v;
        return true;
    }
    bool compose(const View& v) {
        const int x = drawX, y = v.drawY;
        const int columns = int(v.line >> 16);
        const int x0 = x - columns - 2, x1 = x + columns + 1;
        const int right = x + downwell::CompactGemStreakHud::anchor(v.line);
        const int left = x + downwell::CompactGemStreakHud::anchor(-v.line);
        if (v.high) {
            // sprGemBar frame 4 at y - 1 (origin y -2): K R W W W W R K.
            static const unsigned char pens[8] = {3, 2, 1, 1, 1, 1, 2, 3};
            for (int row = 0; row < 8; ++row)
                if (!fill(x0, x1, y + 1 + row, pens[row])) return false;
            const auto& motion = v.sick ? sick_[v.motion] : high_[v.motion];
            return amigaHudStagePlace(owner_.stage(), &right_[v.cap], right, y, -1) &&
                amigaHudStagePlace(owner_.stage(), &left_[v.cap], left, y, -1) &&
                amigaHudStagePlace(owner_.stage(), &motion, x, y + 5, -1);
        }
        // sprGemBar frame 1 at y: K R R R R K; then caps 0 (right), 2 (left).
        static const unsigned char pens[6] = {3, 2, 2, 2, 2, 3};
        for (int row = 0; row < 6; ++row)
            if (!fill(x0, x1, y + 2 + row, pens[row])) return false;
        if (!amigaHudStagePlace(owner_.stage(), &capRight_, right, y, -1) ||
            !amigaHudStagePlace(owner_.stage(), &capLeft_, left, y, -1)) return false;
        // scrGemmyText(x, y + 6, " " + n), centred: red (-1,0), (0,-1),
        // black (1,0), (0,1), white; every layer covers the whole string.
        unsigned d[10], n = 0, value = v.streak;
        do { d[n++] = value % 10; value /= 10; } while (value);
        const int first = x - 4 * int(n + 1) + 8 + 4; // glyph origin (4, 0)
        const AmigaHudArt* glyphs[10];
        for (unsigned i = 0; i < n; ++i) glyphs[i] = &digits_[d[n - 1 - i]];
        if (!amigaHudStageGemmyText(owner_.stage(), glyphs, n, first, y + 6, 8)) return false;
        // sprGemS at x - round(string_width(" n") / 2) + 4.
        return amigaHudStagePlace(owner_.stage(), &icon_, x - 4 * int(n + 1) + 4, y + 5, -1) != 0;
    }

    const UBYTE* game_ = nullptr;
    bool valid_ = false, composed_ = false;
    View content_, shown_;
    AmigaHudMaskedOwner owner_;
    AmigaHudArt digits_[10], right_[3], left_[3], high_[14], sick_[14], icon_, capRight_, capLeft_;
};
#endif

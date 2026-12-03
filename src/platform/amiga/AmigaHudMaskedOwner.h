#ifndef DOWNWELL_AMIGA_HUD_MASKED_OWNER_H
#define DOWNWELL_AMIGA_HUD_MASKED_OWNER_H
#include "AmigaRenderer.h"

// A fixed-HUD writer that shares its region with others: each publish erases
// exactly the pixels its previous publish set (never a rectangle), folded
// into the same masked pass when the region is unchanged. Compose into
// stage() between begin() and publish(); publishing never changes the stage.
// Every composed pixel must have a non-zero pen; HUD art masks already
// exclude pen 0.
struct AmigaHudMaskedOwner {
    bool begin(int x, int y, unsigned words, unsigned rows) {
        composed_ = amigaHudStageBegin(&stage_, x, y, words, rows) != 0;
        return composed_;
    }
    // Republish the last composed stage at row y without composing it
    // again: false before anything was composed.
    bool move(int y) {
        if (!composed_) return false;
        stage_.y = y;
        return true;
    }
    AmigaHudStage* stage() { return &stage_; }
    // Publish the composed stage. fresh: the region was just repainted by
    // another writer, so nothing of ours remains to erase.
    void publish(AmigaRenderer* renderer, bool fresh = false) {
        amigaRendererClearClipRect(renderer);
        if (published_ && !fresh) {
            if (stage_.x != x_ || stage_.y != y_ || stage_.words != words_ || stage_.rows != rows_) eraseSeparately(renderer);
            else {
                amigaRendererPublishHudStageBox(renderer, &stage_, shown_, 0, words_ - 1, 0, rows_);
                return;
            }
        }
        amigaRendererPublishHudStageShown(renderer, &stage_, shown_);
        published_ = true; x_ = stage_.x; y_ = stage_.y; words_ = stage_.words; rows_ = stage_.rows;
    }
    void hide(AmigaRenderer* renderer) {
        if (published_) { amigaRendererClearClipRect(renderer); eraseSeparately(renderer); }
        published_ = false;
    }
    // The HUD layer was repainted by another writer: forget what is shown.
    void invalidate() { published_ = false; }
    bool published() const { return published_; }
    bool composed() const { return composed_; }
    // Whether the last publish covered this region.
    bool shownAt(int x, int y, unsigned words, unsigned rows) const {
        return published_ && x == x_ && y == y_ && words == words_ && rows == rows_;
    }
    // Republish stage words firstWord..lastWord of rows firstRow..endRow-1,
    // recomposed in place over the region shownAt() confirmed (the stage's
    // other words are not read).
    void publishBox(AmigaRenderer* renderer, unsigned firstWord, unsigned lastWord,
                    unsigned firstRow, unsigned endRow) {
        stage_.x = x_; stage_.y = y_;
        amigaRendererPublishHudStageBox(renderer, &stage_, shown_, firstWord, lastWord, firstRow, endRow);
    }

private:
    void eraseSeparately(AmigaRenderer* renderer) {
        amigaRendererEraseHudMask(renderer, x_, y_, words_, rows_, shown_);
    }
    AmigaHudStage stage_;
    UWORD shown_[amigaHudStageRows][amigaHudStageWords] = {};
    bool published_ = false, composed_ = false;
    int x_ = 0, y_ = 0;
    unsigned words_ = 0, rows_ = 0;
};
#endif
